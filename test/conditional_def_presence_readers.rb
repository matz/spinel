# A lone def under a condition only the run time decides is made where its
# branch runs: respond_to?, method_defined? and its kin, and the method lists
# answer whether it ran, for a branch that runs and for one that does not,
# also for a def in a block that may run no time, a name the run gives, and
# a top-level def asked of a class value counting the private ones.
$unset = ENV["SPINEL_TEST_UNSET_VARIABLE"]
class K
  def ran = 1 unless $unset
  def skipped = 2 if $unset
  [].each { def in_block = 3 }
  [1].each { def in_run_block = 4 }
end
if $unset
  def top_skipped = :t
end
unless $unset
  def top_ran = :t
end
k = K.new
p k.respond_to?(:ran), k.respond_to?(:skipped)
p K.method_defined?(:ran), K.public_method_defined?(:skipped)
p K.method_defined?(:in_block), K.method_defined?(:in_run_block)
p K.instance_methods(false).sort
names = [:ran, :skipped, :in_block, :in_run_block]
p names.map { |n| K.method_defined?(n) }
n = names[1]
p K.method_defined?(n), K.public_method_defined?(n), k.respond_to?(n)
p Object.private_method_defined?(:top_skipped), Object.private_method_defined?(:top_ran)
p K.private_method_defined?(:top_skipped), K.private_method_defined?(:top_ran)
p respond_to?(:top_skipped, true), respond_to?(:top_ran, true)
p((k.skipped rescue $!.class), k.ran, k.in_run_block)
