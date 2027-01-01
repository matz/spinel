# JSON.generate(x), with no options and no #to_json in the program, runs on
# the C core's own entry (desugar_json_generate_core), answering the same as
# the full path; keywords, a splat, a forwarder or a nil options argument
# keep the full path.
require "json"
class Plain
  def to_s = "plain"
end
class Bag < Hash; end
module App
  module JSON
    def self.generate(x) = "app #{x}"
  end
  def self.own = JSON.generate([1])
  def self.top = ::JSON.generate([1])
end
class Report
  def generate(x) = "report #{x}"
end
puts JSON.generate({ "a" => 1, b: nil, 3 => [1.5, true, false] })
puts ::JSON.generate([1, 2])
puts JSON.generate(["a", "b\n"])
puts JSON.generate([])
puts JSON.generate(nil)
puts JSON.generate(1)
puts JSON.generate(1.25)
puts JSON.generate(:sym)
puts JSON.generate([Plain.new])
puts JSON.generate(Bag.new.merge!("k" => [1]))
puts JSON.generate("a" => 1)
puts JSON.generate(a: 1)
puts JSON.generate(*[[1, 2]])
puts JSON.generate([1], nil)
def forward(...) = JSON.generate(...)
puts forward([9])
puts [[1], { "z" => 1 }].map { |v| JSON.generate(v) }.join("|")
s = JSON.generate([1])
s << "tail"
puts s, s.encoding
puts App.own, App.top, Report.new.generate(1)
def message
  yield
rescue JSON::GeneratorError, JSON::NestingError => e
  puts "#{e.class}: #{e.message}"
end
message { JSON.generate([Float::NAN]) }
deep = []
100.times { deep = [deep] }
message { JSON.generate(deep) }
