#include <iostream>
#include <string>
#include <map>
#include <vector>
#include <stdexcept>
#include <format>
#include <thread>
#include <atomic>
#include <algorithm>
struct Boom : std::runtime_error { using std::runtime_error::runtime_error; };
int thrower(int n){ if(n>2) throw Boom("boom " + std::to_string(n)); return n; }
int main(){
  std::map<std::string,int> m{{"a",1},{"b",2}};
  std::vector<int> v{5,3,9,1}; std::sort(v.begin(),v.end());
  std::cout << "vec " << v.front() << ".." << v.back() << " map " << m["b"] << "\n";
  try { thrower(7); } catch (const std::exception& e) { std::cout << "caught: " << e.what() << "\n"; }
  try { std::vector<int>().at(3); } catch (const std::out_of_range&) { std::cout << "caught out_of_range\n"; }
  std::cout << std::format("fmt {} {:.2f}\n", 42, 3.14159);
  std::atomic<int> c{0}; std::thread t([&]{ c += 5; }); t.join(); std::cout << "thread " << c << "\n";
  return 0;
}
