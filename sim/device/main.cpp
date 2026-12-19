// sim/device/main.cpp - sim_device: the core as a PC program speaking the link protocol (cycle 20 gate L4,
// plan 20 section 6.7). Binds the loopback address only. Two listeners (WebSocket, TCP lines), one client
// each, a control channel on standard input (never on the wire) and per-process verb coverage.
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <time.h>

#include <map>
#include <memory>
#include <string>
#include <vector>

#include "device.h"
#include "link_proto/Line.h"
#include "link_proto/Session.h"
#include "link_ws/Ws.h"
#include "sysio.h"

using namespace simdev;

namespace {

const char* const kVerbs[9] = {"hello", "profile.put", "profile.get", "profile.list", "profile.delete",
                               "profile.apply", "profile.status", "profile.compile", "phase.set"};

struct Args {
  int ws_port = 0, tcp_port = 0;
  bool control = false, have_cov = false;
  std::string cov_dir;
  Opts dev;
};

bool numArg(const char* s, uint32_t* out) {
  char* e = nullptr;
  errno = 0;
  const unsigned long v = strtoul(s, &e, 10);
  if (errno != 0 || e == s || *e != 0 || v > 0xFFFFFFFFul) return false;
  *out = uint32_t(v);
  return true;
}

bool parseArgs(int argc, char** argv, Args* a) {
  for (int i = 1; i < argc; ++i) {
    const std::string k = argv[i];
    auto val = [&](const char** out) { if (i + 1 >= argc) return false; *out = argv[++i]; return true; };
    const char* v = nullptr;
    uint32_t n = 0;
    if (k == "--ws") { if (!val(&v) || !numArg(v, &n) || n > 65535) return false; a->ws_port = int(n); }
    else if (k == "--tcp") { if (!val(&v) || !numArg(v, &n) || n > 65535) return false; a->tcp_port = int(n); }
    else if (k == "--store") { if (!val(&v)) return false; a->dev.store = v; }
    else if (k == "--ui-class") {
      if (!val(&v)) return false;
      const std::string c = v;
      if (c == "headless") a->dev.ui = app::UiClass::Headless;
      else if (c == "compact") a->dev.ui = app::UiClass::Compact;
      else if (c == "expanded") a->dev.ui = app::UiClass::Expanded;
      else return false;
    }
    else if (k == "--max-bytes") { if (!val(&v) || !numArg(v, &a->dev.max_bytes)) return false; }
    else if (k == "--records") { if (!val(&v) || !numArg(v, &a->dev.records) || a->dev.records == 0) return false; }
    else if (k == "--events-max") { if (!val(&v) || !numArg(v, &a->dev.events_max) || a->dev.events_max == 0) return false; }
    else if (k == "--proto1") a->dev.proto1 = true;
    else if (k == "--coverage") { if (!val(&v)) return false; a->cov_dir = v; a->have_cov = true; }
    else if (k == "--control") a->control = true;
    else return false;
  }
  return true;
}

int listenLoopback(int port, int* bound) {
  const int fd = socket(AF_INET, SOCK_STREAM, 0);
  if (fd < 0) return -1;
  int one = 1;
  setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
  sockaddr_in sa;
  memset(&sa, 0, sizeof sa);
  sa.sin_family = AF_INET;
  sa.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  sa.sin_port = htons(uint16_t(port));
  if (bind(fd, reinterpret_cast<sockaddr*>(&sa), sizeof sa) != 0 || listen(fd, 4) != 0) { sys::closeFd(fd); return -1; }
  socklen_t sl = sizeof sa;
  getsockname(fd, reinterpret_cast<sockaddr*>(&sa), &sl);
  *bound = ntohs(sa.sin_port);
  return fd;
}

bool sendAll(int fd, const uint8_t* p, size_t n) {
  while (n > 0) {
    const ssize_t r = send(fd, p, n, MSG_NOSIGNAL);
    if (r < 0) {
      if (errno == EINTR) continue;
      if (errno == EAGAIN || errno == EWOULDBLOCK) {
        pollfd pf = {fd, POLLOUT, 0};
        if (poll(&pf, 1, 2000) <= 0) return false;
        continue;
      }
      return false;
    }
    p += r;
    n -= size_t(r);
  }
  return true;
}

uint64_t nowMs() {
  timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return uint64_t(ts.tv_sec) * 1000u + uint64_t(ts.tv_nsec / 1000000);
}

// ---- one client ---------------------------------------------------------------------------------------------

struct Client {
  Device* dev;
  int fd = -1;
  bool ws = false;
  bool open = true;              // false: close after the pending output
  bool ready = false;            // TCP: always; WebSocket: after the 101
  bool has_origin = false;
  bool hello_seen = false;       // a caps frame went out on this connection
  std::string head;
  std::vector<uint8_t> msg, linebuf, recbuf, outbuf;
  std::vector<char> sessline;
  ws::Decoder dec;
  linkp::LineAsm la;
  linkp::Session sess;
  Conn conn;
  linkp::Host host;
  // the frames of the request in hand, for the coverage rule
  bool last_ack_ok = false, saw_caps = false;

  Client(Device* d, int f, bool is_ws) : dev(d), fd(f), ws(is_ws) {
    ready = !ws;
    msg.resize(linkp::kMaxLine);
    linebuf.resize(linkp::kMaxLine + 1);
    recbuf.resize(1300);
    outbuf.resize(linkp::kMaxLine + 8);
    sessline.resize(linkp::kMaxLine + 8);
    ws::decoderInit(&dec, msg.data(), msg.size());
    linkp::lineInit(&la, reinterpret_cast<char*>(linebuf.data()), linebuf.size());
    linkp::Buffers b;
    b.rec = recbuf.data(); b.rec_cap = recbuf.size();
    b.out = reinterpret_cast<char*>(outbuf.data()); b.out_cap = linkp::kMaxLine;
    b.ev = d->events(); b.ev_cap = d->eventCap();
    b.line = sessline.data(); b.line_cap = linkp::kMaxLine + 1;
    linkp::sessionInit(&sess, d->caps(), b);
    conn.dev = d;
    conn.emit = [this](const char* p, size_t n) { this->emitFrame(p, n); };
    host = d->host(&conn);
  }
  ~Client() { if (fd >= 0) sys::closeFd(fd); }

  void rawSend(const uint8_t* p, size_t n) {
    if (fd >= 0 && !sendAll(fd, p, n)) open = false;
  }
  // One frame, "\n" included.
  void emitFrame(const char* p, size_t n) {
    if (n >= 11 && memcmp(p, "{\"t\":\"caps\"", 11) == 0) { saw_caps = true; hello_seen = true; }
    last_ack_ok = false;
    if (n >= 10 && memcmp(p, "{\"t\":\"ack\"", 10) == 0) {
      const size_t lim = n < 96 ? n : 96;
      const std::string head_(p, lim);
      last_ack_ok = head_.find("\"ok\":true") != std::string::npos;
    }
    if (ws) {
      std::vector<uint8_t> f(n + 16);
      const size_t m = ws::frameText(p, n > 0 && p[n - 1] == '\n' ? n - 1 : n, f.data(), f.size());
      if (m > 0) rawSend(f.data(), m);
    } else {
      rawSend(reinterpret_cast<const uint8_t*>(p), n);
    }
  }
  void sendFrame(const std::string& s) {
    const std::string t = s + "\n";
    emitFrame(t.data(), t.size());
  }
  void sendClose(uint16_t code) {
    uint8_t f[16];
    const size_t m = ws::frameClose(code, f, sizeof f);
    if (m > 0) rawSend(f, m);
    open = false;
  }
};

struct Coverage {
  std::map<std::string, uint64_t> n;
  Coverage() { for (const char* v : kVerbs) n[v] = 0; }
};

// The verb of the request the session just read (unescaped, so a spelled-out verb is not counted).
std::string verbOf(const linkp::Session& s) {
  for (size_t i = 0; i < s.nm; ++i) {
    const linkp::Member& m = s.m[i];
    if (m.key_len == 1 && m.key[0] == 't' && m.type == 1 && m.esc == 0 && m.val != nullptr) return std::string(m.val, m.val_len);
  }
  return std::string();
}

void countRequest(Client* c, Coverage* cov, bool had_hello) {
  if (!c->ws || !c->has_origin) return;
  const std::string v = verbOf(c->sess);
  auto it = cov->n.find(v);
  if (it == cov->n.end()) return;
  if (v == "hello") { if (c->saw_caps) ++it->second; return; }
  if (had_hello && c->last_ack_ok) ++it->second;
}

void handleLine(Client* c, Coverage* cov, const char* line, size_t n) {
  const bool had_hello = c->hello_seen;
  c->saw_caps = false;
  c->last_ack_ok = false;
  linkp::onLine(&c->sess, c->host, line, n);
  countRequest(c, cov, had_hello);
}

// ---- reading ------------------------------------------------------------------------------------------------

void feedTcp(Client* c, Coverage* cov, const uint8_t* p, size_t n) {
  size_t at = 0;
  while (at < n && c->open) {
    size_t used = 0, ll = 0;
    const char* ln = nullptr;
    const linkp::LineEv e = linkp::lineFeed(&c->la, p + at, n - at, &used, &ln, &ll);
    at += used;
    if (e == linkp::LineEv::Line) handleLine(c, cov, ln, ll);
    else if (e == linkp::LineEv::Overflow) linkp::onOverflow(&c->sess, c->host);
    else if (used == 0) break;
  }
}

void feedWsFrames(Client* c, Coverage* cov, const uint8_t* p, size_t n) {
  size_t at = 0;
  while (at < n && c->open) {
    size_t used = 0, tl = 0;
    const char* t = nullptr;
    const ws::Feed e = ws::feed(&c->dec, p + at, n - at, &used, &t, &tl);
    at += used;
    if (e == ws::Feed::Text) handleLine(c, cov, t, tl);
    else if (e == ws::Feed::Ping) {
      uint8_t f[140];
      const size_t m = ws::framePong(t, tl, f, sizeof f);
      if (m > 0) c->rawSend(f, m);
    }
    else if (e == ws::Feed::Close) c->sendClose(c->dec.close_code == 1005 ? 1000 : c->dec.close_code);
    else if (e == ws::Feed::Bad) c->sendClose(c->dec.close_code);
    else if (e == ws::Feed::TooBig) c->sendClose(1009);
    else if (used == 0) break;
  }
}

bool hasOrigin(const std::string& head) {
  std::string low = head;
  for (char& ch : low) ch = char(tolower(static_cast<unsigned char>(ch)));
  return low.find("\r\norigin:") != std::string::npos;
}

void feedWs(Client* c, Coverage* cov, const uint8_t* p, size_t n) {
  if (c->ready) { feedWsFrames(c, cov, p, n); return; }
  c->head.append(reinterpret_cast<const char*>(p), n);
  const size_t end = c->head.find("\r\n\r\n");
  if (end == std::string::npos && c->head.size() <= 1024) return;       // more of the head to come
  const size_t headlen = end == std::string::npos ? c->head.size() : end + 4;
  std::string req = c->head.substr(0, headlen);
  std::string rest = c->head.substr(headlen);
  std::vector<char> out(2048);
  int status = 0;
  const size_t m = ws::handshakeReply(req.c_str(), req.size(), out.data(), out.size(), &status);
  if (m > 0) c->rawSend(reinterpret_cast<const uint8_t*>(out.data()), m);
  if (status != 101) { c->open = false; return; }
  c->ready = true;
  c->has_origin = hasOrigin(req);
  c->head.clear();
  c->sendFrame(c->dev->linkFrame());                                     // the greeting
  if (!rest.empty()) feedWsFrames(c, cov, reinterpret_cast<const uint8_t*>(rest.data()), rest.size());
}

// ---- control channel ----------------------------------------------------------------------------------------

struct Ctl { std::string buf; bool eof = false; };

}  // namespace

int main(int argc, char** argv) {
  Args a;
  if (!parseArgs(argc, argv, &a)) {
    fprintf(stderr, "usage: sim_device [--ws <port>] [--tcp <port>] [--store <file>] [--ui-class headless|compact|expanded]\n"
                    "                  [--max-bytes <n>] [--records <n>] [--events-max <n>] [--proto1] [--coverage <dir>] [--control]\n");
    return 2;
  }
  sys::installSignals();

  Device dev(a.dev);
  int ws_port = 0, tcp_port = 0;
  const int lws = listenLoopback(a.ws_port, &ws_port);
  const int ltcp = listenLoopback(a.tcp_port, &tcp_port);
  if (lws < 0 || ltcp < 0) { fprintf(stderr, "sim_device: cannot listen on the loopback address\n"); return 1; }
  printf("SIMDEV ws=%d tcp=%d pid=%d\n", ws_port, tcp_port, sys::pid());
  fflush(stdout);

  Coverage cov;
  std::unique_ptr<Client> cws, ctcp;
  Ctl ctl;
  uint64_t next_tel = nowMs() + 125;

  auto accept1 = [&](int lfd, bool is_ws, std::unique_ptr<Client>* slot) {
    sockaddr_in pa;
    socklen_t pl = sizeof pa;
    const int fd = accept(lfd, reinterpret_cast<sockaddr*>(&pa), &pl);
    if (fd < 0) return;
    char peer[INET_ADDRSTRLEN] = {0};
    inet_ntop(AF_INET, &pa.sin_addr, peer, sizeof peer);
    if (strcmp(peer, "127.0.0.1") != 0) { sys::closeFd(fd); return; }
    int one = 1;
    setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
    slot->reset(new Client(&dev, fd, is_ws));            // a new accept replaces the old client
    if (!is_ws) (*slot)->sendFrame(dev.linkFrame());     // the greeting
  };

  auto control = [&](const std::string& line) {
    std::string err;
    bool ok = true;
    if (line.compare(0, 5, "load ") == 0) ok = dev.load(line.substr(5), &err);
    else if (line == "reset") ok = dev.reset(&err);
    else if (line == "drop") { cws.reset(); ctcp.reset(); }
    else if (line == "damage") ok = dev.damage(&err);
    else if (line.compare(0, 10, "fail-sync ") == 0) {
      uint32_t n = 0;
      if (numArg(line.c_str() + 10, &n)) dev.failSync(n); else { ok = false; err = "bad count"; }
    }
    else { ok = false; err = "unknown command"; }
    if (ok) printf("CTL ok\n"); else printf("CTL error %s\n", err.c_str());
    fflush(stdout);
  };

  while (!sys::stopRequested()) {
    pollfd pf[5];
    int np = 0, i_ws = -1, i_tcp = -1, i_cws = -1, i_ctcp = -1, i_in = -1;
    pf[np] = {lws, POLLIN, 0}; i_ws = np++;
    pf[np] = {ltcp, POLLIN, 0}; i_tcp = np++;
    if (cws) { pf[np] = {cws->fd, POLLIN, 0}; i_cws = np++; }
    if (ctcp) { pf[np] = {ctcp->fd, POLLIN, 0}; i_ctcp = np++; }
    if (a.control && !ctl.eof) { pf[np] = {0, POLLIN, 0}; i_in = np++; }
    const uint64_t t = nowMs();
    int wait = next_tel > t ? int(next_tel - t) : 0;
    if (poll(pf, nfds_t(np), wait) < 0 && errno != EINTR) break;
    if (sys::stopRequested()) break;

    if (i_ws >= 0 && (pf[i_ws].revents & POLLIN)) accept1(lws, true, &cws);
    if (i_tcp >= 0 && (pf[i_tcp].revents & POLLIN)) accept1(ltcp, false, &ctcp);
    if (i_in >= 0 && (pf[i_in].revents & (POLLIN | POLLHUP))) {
      char b[512];
      const long r = sys::readFd(0, b, sizeof b);
      if (r <= 0) ctl.eof = true;
      else {
        ctl.buf.append(b, size_t(r));
        size_t nl;
        while ((nl = ctl.buf.find('\n')) != std::string::npos) {
          std::string ln = ctl.buf.substr(0, nl);
          ctl.buf.erase(0, nl + 1);
          while (!ln.empty() && (ln.back() == '\r' || ln.back() == ' ')) ln.pop_back();
          if (!ln.empty()) control(ln);
        }
      }
    }
    // pollfd indexes are stale after an accept replaced a client: read only a client that was polled and is still the same.
    auto serve = [&](std::unique_ptr<Client>* slot, int idx, bool is_ws) {
      if (!*slot || idx < 0 || !(pf[idx].revents & (POLLIN | POLLHUP | POLLERR)) || (*slot)->fd != pf[idx].fd) return;
      uint8_t buf[4096];
      const ssize_t r = recv((*slot)->fd, buf, sizeof buf, 0);
      if (r <= 0) { slot->reset(); return; }
      if (is_ws) feedWs(slot->get(), &cov, buf, size_t(r)); else feedTcp(slot->get(), &cov, buf, size_t(r));
      if (!(*slot)->open) slot->reset();
    };
    serve(&cws, i_cws, true);
    serve(&ctcp, i_ctcp, false);

    if (nowMs() >= next_tel) {
      next_tel = nowMs() + 125;
      for (std::unique_ptr<Client>* s : {&cws, &ctcp}) {
        if (*s && (*s)->ready) {
          (*s)->sendFrame(dev.telFrame());
          if (!(*s)->open) s->reset();
        }
      }
    }
  }

  if (a.have_cov) {
    mkdir(a.cov_dir.c_str(), 0755);
    const std::string path = a.cov_dir + "/cov." + std::to_string(sys::pid()) + ".txt";
    FILE* f = fopen(path.c_str(), "w");
    if (f) {
      for (const char* v : kVerbs) fprintf(f, "verb.%s=%llu\n", v, static_cast<unsigned long long>(cov.n[v]));
      fclose(f);
    }
  }
  return 0;
}
