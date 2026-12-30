# A method_missing alone never makes respond_to?(:to_str) true, so a Symbol
# or nil subject has no to_str: String#=== gives false.
class Proxy
  def method_missing(n, *a) = n
end
class SS < String
  def ==(o) = true
end
t = SS.new("q")
p(case :q when t then 1 else 0 end)
p(case nil when t then 1 else 0 end)
p Proxy.new.hi
