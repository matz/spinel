# A module's own ENV is its constant for every method, not the environment:
# the calls that read a copy of the environment (to_h, each, map, ...) and
# the ones ENV alone has an arm for.
module M
  ENV = { "a" => "1", "b" => "2" }
  def self.reads
    p ENV.to_h, ENV.keys, ENV.values, ENV.size
    ENV.each { |k, v| puts "#{k}=#{v}" }
    p ENV.map { |k, v| k + v }, ENV.select { |k, _| k == "a" }
    p ENV.fetch("zz") { |k| k * 2 }, ENV.value?("2"), ENV.any? { |_, v| v == "2" }
    p ENV.sort_by { |_, v| -v.to_i }, ENV.values_at("a", "zz")
  end
  def self.writes
    ENV["c"] ||= "3"
    ENV["a"] += "1"
    p ENV.delete("b")
    ENV.delete_if { |k, _| k == "c" }
    p ENV
    p ENV.clear.size
  end
end

class Settings
  ENV = { one: 1, two: 2 }
  def total = ENV.each_value.sum
  def names = ENV.map { |k, v| [k, v] }
  def big = ENV.reject { |_, v| v < 2 }
end

M.reads
M.writes
s = Settings.new
p s.total, s.names, s.big

ENV["SP_MODULE_ENV"] = "real"
p ENV.to_h["SP_MODULE_ENV"], ENV.select { |k, _| k == "SP_MODULE_ENV" }
p ENV.any? { |k, v| k == "SP_MODULE_ENV" && v == "real" }, M::ENV.to_h
ENV["SP_MODULE_ENV_2"] ||= "two"
p ENV.values_at("SP_MODULE_ENV", "SP_MODULE_ENV_2")
