#include <unistd.h>

#include <algorithm>
#include <array>
#include <bitset>
#include <chrono>
#include <cmath>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <queue>
#include <random>
#include <string>
#include <thread>
#include <vector>
using namespace std;
constexpr int W = 18, H = 12, N = W * H, K = 16, Depth = 32;
using Mask = bitset<N>;
vector<int> edges[N];
Mask walls;
int apple, capacity;
int dist(int a, int b) { return abs(a % W - b % W) + abs(a / W - b / W); }
struct Snake {
  vector<int> body;
  Mask used;
  int head() const { return body.front(); }
  int tail() const { return body.back(); }
  bool legal(int x) const { return !walls[x] && (x == tail() || !used[x]); }
  int exits() const {
    int count = 0;
    for (int x : edges[head()]) count += legal(x);
    return count;
  }
  void move(int x, bool grow) {
    if (!grow) {
      used.reset(tail());
      body.pop_back();
    }
    body.insert(body.begin(), x);
    used.set(x);
  }
};
array<int, N> distances(int src, Mask blocked) {
  array<int, N> d;
  d.fill(N);
  int q[N], l = 0, r = 0;
  q[r++] = src;
  d[src] = 0;
  while (l < r) {
    int u = q[l++];
    for (int v : edges[u])
      if (!blocked[v] && d[v] == N) {
        d[v] = d[u] + 1;
        q[r++] = v;
      }
  }
  return d;
}
void generate(mt19937& rng, Snake& s) {
  walls.reset();
  s.body = {6 * W + 8, 6 * W + 7, 6 * W + 6};
  s.used.reset();
  for (int x : s.body) s.used.set(x);
  vector<int> cells;
  for (int i = 0; i < N; i++)
    if (dist(i, s.head()) > 3 && !s.used[i]) cells.push_back(i);
  shuffle(cells.begin(), cells.end(), rng);
  // Keep the free board connected, with no one-square dead ends.
  for (int x : cells) {
    walls.set(x);
    auto d = distances(s.head(), walls);
    for (int i = 0; i < N; i++)
      if (!walls[i]) {
        int count = 0;
        for (int v : edges[i]) count += !walls[v];
        if (count < 2 || d[i] == N) {
          walls.reset(x);
          break;
        }
      }
    if (walls.count() >= 25) break;
  }
  capacity = N - walls.count();
}
int food(const Snake& s, mt19937& rng) {
  int n = capacity - int(s.body.size());
  if (!n) return -1;
  int k = uniform_int_distribution<int>(0, n - 1)(rng);
  for (int i = 0; i < N; i++)
    if (!walls[i] && !s.used[i] && k-- == 0) return i;
  return -1;
}
// Root the block-cut tree at the head. Each block contributes at most
// all its vertices except the entry, followed by ONE child branch.
struct Blocks {
  Mask blocked;
  int tin[N]{}, low[N]{}, bound[N]{}, clock = 0, stack[N], top = 0, largest = 0,
                                      root;
  void visit(int u, int p) {
    tin[u] = low[u] = ++clock;
    stack[top++] = u;
    for (int v : edges[u])
      if (v != p && !blocked[v]) {
        if (tin[v]) {
          low[u] = min(low[u], tin[v]);
          continue;
        }
        visit(v, u);
        low[u] = min(low[u], low[v]);
        if (low[v] >= tin[u]) {
          int extra = 0, size = 0, x;
          do {
            x = stack[--top];
            ++size;
            extra = max(extra, bound[x]);
          } while (x != v);
          bound[u] = max(bound[u], size + extra);
          if (u == root) largest = max(largest, size + 1);
        }
      }
  }
  Blocks(int h, Mask m) : blocked(m), root(h) {
    blocked.reset(h);
    visit(h, -1);
  }
};
// Try to enter an original body cell on its first free tick.
// Only test routes without growth. Failure is inconclusive.
bool timed(Snake& s, int gate, int remaining, int& budget) {
  int d = dist(s.head(), gate);
  if (budget <= 0 || d > remaining || (remaining - d) % 2) return false;
  --budget;
  for (int v : edges[s.head()])
    if (s.legal(v)) {
      if (remaining == 1) {
        if (v == gate) return true;
        continue;
      }
      if (v == gate || v == apple) continue;
      Snake next = s;
      next.move(v, false);
      if (timed(next, gate, remaining - 1, budget)) return true;
    }
  return false;
}
struct Info {
  int area = 0, upper = 0, block = 0, gate = 0;
  bool tail = false;
};
Info analyze(Snake s) {
  Blocks b(s.head(), walls | s.used);
  Info a{b.clock - 1, b.bound[s.head()], b.largest};
  int len = int(s.body.size());
  for (int t = 1; t < len; t++) {
    int g = s.body[len - t];
    bool touches = false;
    for (int v : edges[g])
      if (b.tin[v]) touches = true;
    if (!touches) continue;
    if (t == 1) a.tail = true;
    if (a.tail || t > 12) break;
    int budget = 200;
    if (timed(s, g, t, budget)) {
      a.gate = t;
      break;
    }
  }
  return a;
}
struct Node {
  Snake s;
  int first, steps;
  double score;
  bool operator<(const Node& o) const { return score > o.score; }
};
struct Decision {
  int next = -1;
  Info info;
  int depth = 0;
  bool eat = false;
};
Decision plan(const Snake& start, const array<int, N>& heat, bool structure) {
  auto d = distances(apple, walls);
  vector<Node> beam{{start, -1, 0, 0}};
  double best = -1e9;
  Decision answer;
  auto evaluate = [&](const Node& n, bool ate) {
    Info a;
    double score = n.score - 0.45 * n.steps + (ate ? 50 : 0);
    if (structure) {
      a = analyze(n.s);
      int len = int(n.s.body.size());
      score += a.tail ? 24 : a.gate ? 9 : -10;
      score += 0.45 * min(a.upper, 32) + 0.25 * min(a.block, 24);
      if (!a.tail && !a.gate && a.upper < min(len, 12)) score -= 95;
    }
    if (score > best) {
      best = score;
      answer = {n.first, a, n.steps, ate};
    }
  };
  for (int t = 1; t <= Depth && !beam.empty(); t++) {
    priority_queue<Node> heap;
    vector<Node> goals;
    for (auto& n : beam)
      for (int v : edges[n.s.head()])
        if (n.s.legal(v)) {
          bool eat = v == apple;
          Node child{n.s, t == 1 ? v : n.first, t, 0};
          child.s.move(v, eat);
          int exits = child.s.exits();
          if (int(child.s.body.size()) == capacity)
            return {child.first, {}, t, true};
          if (!exits) continue;
          child.score =
              -4 * d[v] + 1.4 * exits - 0.7 * heat[v] - 1.5 * heat[child.first];
          if (eat) {
            goals.push_back(child);
            continue;
          }
          heap.push(child);
          if (heap.size() > K) heap.pop();
        }
    for (auto& n : goals) evaluate(n, true);
    if (answer.eat && (!structure || answer.info.tail)) break;
    beam.clear();
    while (!heap.empty()) {
      beam.push_back(heap.top());
      heap.pop();
    }
    if (!beam.empty() && (t == 1 || t % 4 == 0 || t == Depth)) {
      for (auto& n : beam) evaluate(n, false);
    }
  }
  if (answer.next < 0)
    for (int x : edges[start.head()])
      if (start.legal(x)) {
        answer.next = x;
        break;
      }
  return answer;
}
volatile sig_atomic_t stopped = 0;
void draw(const Snake& s, const array<int, N>& trace, int step, unsigned seed,
          Decision p) {
  string out =
      "\033[H\033[1;96m SNAKE LAB   /   BLOCK-CUT TREE     \033[0m\033[K\n";
  out += " Seed " + to_string(seed) + "   Apples " +
         to_string(s.body.size() - 3) + "   Step " + to_string(step) +
         "\033[K\n";
  out += " +" + string(W * 2, '-') + "+\033[K\n";
  for (int y = 0; y < H; y++) {
    out += " |";
    for (int x = 0; x < W; x++) {
      int i = y * W + x;
      if (walls[i])
        out += "\033[38;5;60m##";
      else if (i == s.head())
        out += "\033[1;93m@@";
      else if (i == s.tail())
        out += "\033[0;36mTT";
      else if (s.used[i])
        out += "\033[0;92m[]";
      else if (i == apple)
        out += "\033[1;91m()";
      else if (trace[i])
        out += "\033[0;94m..";
      else
        out += "  ";
    }
    out += "\033[0m|\033[K\n";
  }
  out += " +" + string(W * 2, '-') + "+\033[K\n";
  out += " @@ head   TT tail   () apple   .. trail\033[K\n";
  if (p.depth) {
    out += " Forecast +" + to_string(p.depth) + (p.eat ? "  apple" : "  move") +
           "   area " + to_string(p.info.area) + "\033[K\n";
    out += " Static upper bound " + to_string(p.info.upper) + "   block " +
           to_string(p.info.block) + "\033[K\n";
    out += " Tail link " + string(p.info.tail ? "yes" : "no") +
           "   timed entry " + (p.info.gate ? to_string(p.info.gate) : "--") +
           "\033[K\n";
  }
  out += " Ctrl+C to stop\033[K\033[J";
  cout << out << flush;
}
int check();
int main(int argc, char** argv) {
  unsigned seed = random_device{}();
  int limit = 600, ms = 95, runs = 1;
  bool batch = false, structure = true;
  for (int i = 1; i < argc; i++) {
    string opt = argv[i];
    if (opt == "--check") continue;
    if (opt == "--plain")
      structure = false;
    else if (i + 1 < argc && opt == "--seed")
      seed = stoul(argv[++i]);
    else if (i + 1 < argc && opt == "--steps")
      limit = stoi(argv[++i]);
    else if (i + 1 < argc && opt == "--ms")
      ms = stoi(argv[++i]);
    else if (i + 1 < argc && opt == "--batch") {
      batch = true;
      runs = stoi(argv[++i]);
    } else {
      cerr << "./snake [--seed N] [--steps 600] [--ms 95] [--batch 10] "
              "[--plain]\n";
      return 1;
    }
  }
  if (limit < 1 || ms < 0 || runs < 1) return 1;
  for (int i = 0; i < N; i++)
    for (int v : {i - W, i + 1, i + W, i - 1})
      if (v >= 0 && v < N && dist(i, v) == 1) edges[i].push_back(v);
  signal(SIGINT, [](int) { stopped = 1; });
  if (argc == 2 && string(argv[1]) == "--check") return check();
  if (!batch) cout << "\033[2J\033[?25l";
  int total = 0, trapped = 0, wins = 0, completed = 0;
  for (int r = 0; r < runs && !stopped; r++) {
    mt19937 rng(seed + r);
    Snake s;
    generate(rng, s);
    apple = food(s, rng);
    array<int, N> trace{}, heat{};
    int step = 0;
    string status = "limit";
    while (!stopped) {
      Decision p;
      if (apple == -1) {
        status = "won";
        wins++;
      } else if (step < limit)
        p = plan(s, heat, structure);
      if (!batch) {
        draw(s, trace, step, seed + r, p);
        this_thread::sleep_for(chrono::milliseconds(ms));
      }
      if (p.next < 0) {
        if (step < limit && apple != -1) {
          status = "trapped";
          ++trapped;
        }
        break;
      }
      for (auto& t : trace)
        if (t) --t;
      trace[s.tail()] = 18;
      heat[s.head()]++;
      bool ate = p.next == apple;
      s.move(p.next, ate);
      step++;
      if (ate) {
        apple = food(s, rng);
        heat.fill(0);
      }
    }
    if (!batch) cout << "\033[?25h\n";
    cout << "seed=" << seed + r << " apples=" << s.body.size() - 3
         << " steps=" << step << " " << (stopped ? "stopped" : status) << "\n";
    total += s.body.size() - 3;
    completed++;
  }
  if (batch && completed)
    cout << "mean=" << double(total) / completed << " trapped=" << trapped
         << " wins=" << wins << "\n";
}

// H-X-A-B-G with a square above A-B and a three-cell branch below X.
// G is the sixth cell from the tail, reachable on tick 6 via X,A,C,D,B.
int check() {
  Snake s;
  s.body = {37, 19, 1, 2, 3, 4, 5, 23, 41, 42, 43, 44, 45, 46};
  walls.set();
  for (int x : s.body) {
    s.used.set(x);
    walls.reset(x);
  }
  for (int x : {38, 39, 40, 21, 22, 56, 74, 92, 47}) walls.reset(x);
  apple = 47;
  Info a = analyze(s);
  int n = 200;
  bool early = timed(s, 41, 5, n);
  cout << "area=" << a.area << " upper=" << a.upper << " entry=" << a.gate
       << " tick5=" << early << endl;
  return !(a.area == 8 && a.upper == 5 && a.gate == 6 && !early);
}
