# A top-level include that may not run, of the one module Object's includes
# name, beside a later include of the same module: Object has the module
# from the first that runs.
module RpA
  def rp_f = :a
end
if ARGV.empty? then include RpA end
p rp_f
2.times { include RpA }
p rp_f
include RpA
p 1.rp_f
