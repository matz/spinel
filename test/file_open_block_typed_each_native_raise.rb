# As file_open_block_typed_each_abstract_raise, with the abstract method in
# a native class (IO::Buffer reopened). A bare call there that no native
# binding takes answers anything, but a Kernel call that never returns has
# no value there either, so outcome_for answers only a Gaussian and the
# inner block stays inline (infer-test checks the C has no Proc call).
require "tmpdir"

def write_values(path, values)
  File.open(path, "w") do |f|
    values.each { |v| f.puts v.to_s }
  end
  0
end
class Gaussian
  def initialize(m) = @m = m
  def map_prediction(fit) = fit.map { |v| v + @m }
end

class IO::Buffer
  def make_outcome(m)
    raise NotImplementedError
  end
end

def outcome_for(buf, m) = buf ? buf.make_outcome(m) : Gaussian.new(m)

buf = IO::Buffer.new(4)
path = File.join(Dir.tmpdir, "spinel_fob_native_raise_#{Process.pid}.txt")
write_values(path, outcome_for(nil, 0.5).map_prediction([1.0, 2.0]))
puts File.read(path)
begin
  outcome_for(buf, 0.5)
rescue NotImplementedError => e
  p e.class
end
File.delete(path)
