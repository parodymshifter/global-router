// selftest_helpers.h -- the self-test helpers pd39route and sroute share: the failure count, check(), parse() and segsConnected().
// Included once, inside `namespace selftest`, by pd39_selftest.h's first part and by sroute_selftest.h (one copy instead of two;
// Part 286, clone pass of 2026-12-22). Not a standalone header: it uses what those two files include and readGr / Seg / Design from gr_io.
#pragma once

int failures = 0;
void check(bool cond, const std::string &what) {
  std::cout << (cond ? "  ok   " : "  FAIL ") << what << "\n";
  if (!cond) {
    ++failures;
  }
}

Design parse(const std::string &path, const char *text) {
  std::ofstream out(path);
  out << text;
  out.close();
  return readGr(path);
}

bool segsConnected(const std::vector<Seg> &segs) {
  std::vector<long long> nodes;
  std::vector<std::pair<long long, long long>> links;
  auto key = [&](int x, int y, int l) {
    return (static_cast<long long>(l) * 100000 + y) * 100000 + x;
  };
  for (const Seg &s : segs) {
    bool sameLayer = s.l1 == s.l2;
    if (sameLayer && s.x1 == s.x2) {
      for (int y = std::min(s.y1, s.y2); y <= std::max(s.y1, s.y2); ++y) {
        nodes.push_back(key(s.x1, y, s.l1));
      }
      for (int y = std::min(s.y1, s.y2); y < std::max(s.y1, s.y2); ++y) {
        links.emplace_back(key(s.x1, y, s.l1), key(s.x1, y + 1, s.l1));
      }
    } else if (sameLayer && s.y1 == s.y2) {
      for (int x = std::min(s.x1, s.x2); x <= std::max(s.x1, s.x2); ++x) {
        nodes.push_back(key(x, s.y1, s.l1));
      }
      for (int x = std::min(s.x1, s.x2); x < std::max(s.x1, s.x2); ++x) {
        links.emplace_back(key(x, s.y1, s.l1), key(x + 1, s.y1, s.l1));
      }
    } else {
      nodes.push_back(key(s.x1, s.y1, s.l1));
      nodes.push_back(key(s.x1, s.y1, s.l2));
      links.emplace_back(key(s.x1, s.y1, s.l1), key(s.x1, s.y1, s.l2));
    }
  }
  std::sort(nodes.begin(), nodes.end());
  nodes.erase(std::unique(nodes.begin(), nodes.end()), nodes.end());
  if (nodes.empty()) {
    return true;
  }
  std::vector<int> parent(nodes.size());
  for (size_t i = 0; i < nodes.size(); ++i) {
    parent[i] = static_cast<int>(i);
  }
  std::function<int(int)> find = [&](int a) {
    while (parent[a] != a) {
      parent[a] = parent[parent[a]];
      a = parent[a];
    }
    return a;
  };
  auto idx = [&](long long k) {
    return static_cast<int>(std::lower_bound(nodes.begin(), nodes.end(), k) - nodes.begin());
  };
  for (auto &lk : links) {
    int a = find(idx(lk.first)), b = find(idx(lk.second));
    if (a != b) {
      parent[a] = b;
    }
  }
  int root = find(0);
  for (size_t i = 0; i < nodes.size(); ++i) {
    if (find(static_cast<int>(i)) != root) {
      return false;
    }
  }
  return true;
}
