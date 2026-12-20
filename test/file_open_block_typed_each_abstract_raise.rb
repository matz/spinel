# As file_open_block_typed_each_io_buffer, with the Array an abstract
# method's caller answers: Estimator#make_outcome only raises, and a
# subclass's answers the model. A Kernel call that never returns has no
# value, so the base method adds nothing to what fit answers. Read as a
# builtin call's answer, its value took the contents of every Array the
# walks merged with it: the IO::Buffer in `keep` in the closed walk, and,
# with the table's rows past the open walk's cap, everything there. The
# inner block then read as maybe IO::Buffer#each and File.open's block was
# lifted to a Proc (infer-test checks the C has no Proc call).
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

class Estimator
  def fit
    outcome = make_outcome(0.5)
    CHECKS.each { |row| outcome.map_prediction(row) }
    outcome
  end

  def make_outcome(m)
    raise NotImplementedError
  end
end

class Regressor < Estimator
  def make_outcome(m) = Gaussian.new(m)
end

# 59 rows: one object each, past the open walk's cap together
CHECKS = [
  [0.0], [1.0], [2.0], [3.0], [4.0], [5.0], [6.0], [7.0], [8.0], [9.0],
  [10.0], [11.0], [12.0], [13.0], [14.0], [15.0], [16.0], [17.0], [18.0], [19.0],
  [20.0], [21.0], [22.0], [23.0], [24.0], [25.0], [26.0], [27.0], [28.0], [29.0],
  [30.0], [31.0], [32.0], [33.0], [34.0], [35.0], [36.0], [37.0], [38.0], [39.0],
  [40.0], [41.0], [42.0], [43.0], [44.0], [45.0], [46.0], [47.0], [48.0], [49.0],
  [50.0], [51.0], [52.0], [53.0], [54.0], [55.0], [56.0], [57.0], [58.0]
]
est = Regressor.new
keep = [IO::Buffer.new(0), est]
p keep.size
path = File.join(Dir.tmpdir, "spinel_fob_abstract_#{Process.pid}.txt")
write_values(path, est.fit.map_prediction([1.0, 2.0]))
puts File.read(path)
begin
  Estimator.new.fit
rescue NotImplementedError => e
  p e.class
end
File.delete(path)
