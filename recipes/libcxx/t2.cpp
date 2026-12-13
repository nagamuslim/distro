// libcxx guest test 2: RTTI, exception_ptr across threads, filesystem, regex, chrono, sync primitives, streams, ranges
#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <exception>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <memory>
#include <mutex>
#include <optional>
#include <random>
#include <ranges>
#include <regex>
#include <sstream>
#include <thread>
#include <typeinfo>
#include <unordered_map>
#include <variant>
#include <vector>
namespace fs = std::filesystem;
struct Base { virtual ~Base() = default; };
struct Derived : Base {};
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::cout << "FAIL line " << __LINE__ << ": " #c "\n"; ++fails; } } while (0)
int main() {
  std::unique_ptr<Base> b = std::make_unique<Derived>();
  CHECK(dynamic_cast<Derived*>(b.get()) != nullptr);
  CHECK(std::string(typeid(*b).name()).find("Derived") != std::string::npos);
  try { dynamic_cast<Derived&>(*std::make_unique<Base>()); CHECK(false); } catch (const std::bad_cast&) {}
  std::exception_ptr ep; std::thread([&] { try { throw std::runtime_error("from thread"); } catch (...) { ep = std::current_exception(); } }).join();
  try { std::rethrow_exception(ep); } catch (const std::runtime_error& e) { CHECK(std::string(e.what()) == "from thread"); }
  fs::path d = "/tmp/libcxx-test"; fs::remove_all(d); fs::create_directories(d / "a/b");
  { std::ofstream(d / "a/b/f.txt") << "hello\nworld\n"; }
  CHECK(fs::exists(d / "a/b/f.txt") && fs::file_size(d / "a/b/f.txt") == 12);
  int n = 0; for (auto& e : fs::recursive_directory_iterator(d)) { (void)e; ++n; } CHECK(n == 3);
  std::ifstream in(d / "a/b/f.txt"); std::string l1, l2; std::getline(in, l1); std::getline(in, l2); CHECK(l1 == "hello" && l2 == "world");
  std::regex re(R"((\w+)@(\w+)\.com)"); std::smatch m; std::string s = "mail bob@example.com now";
  CHECK(std::regex_search(s, m, re) && m[1] == "bob" && m[2] == "example");
  auto t0 = std::chrono::steady_clock::now(); std::this_thread::sleep_for(std::chrono::milliseconds(30));
  CHECK(std::chrono::steady_clock::now() - t0 >= std::chrono::milliseconds(25));
  std::mutex mu; std::condition_variable cv; bool ready = false; int sum = 0;
  std::vector<std::thread> ts; for (int i = 1; i <= 4; ++i) ts.emplace_back([&, i] { std::unique_lock lk(mu); cv.wait(lk, [&] { return ready; }); sum += i; });
  { std::lock_guard lk(mu); ready = true; } cv.notify_all(); for (auto& t : ts) t.join(); CHECK(sum == 10);
  std::mt19937 g(42); CHECK(g() == 1608637542u);
  std::unordered_map<std::string, std::vector<int>> um; um["x"].push_back(1); CHECK(um.at("x").size() == 1);
  std::variant<int, std::string> v = std::string("s"); CHECK(std::holds_alternative<std::string>(v));
  std::optional<int> o; CHECK(!o.has_value());
  std::function<int(int)> f = [](int x) { return x * 2; }; CHECK(f(21) == 42);
  auto sq = std::views::iota(1, 6) | std::views::transform([](int x) { return x * x; }); int acc = 0; for (int x : sq) acc += x; CHECK(acc == 55);
  std::ostringstream os; os.imbue(std::locale::classic()); os << 1234567 << ' ' << 2.5; CHECK(os.str() == "1234567 2.5");
  fs::remove_all(d);
  std::cout << (fails ? "libcxx-test2 FAILED\n" : "libcxx-test2-ok\n");
  return fails;
}
