# A tuple's Hash holding an Array literal, handed on in a method's block:
# the block runs at each call, where a read of the table's place could
# reach another constant by then. The loop stays as written.
TP = [
  [:a, :x, {default: []}],
  [:b, :y, {default: {}}],
]
class Job
  def self.keep(name, **o) = ((@k ||= {})[name] = o[:default])
  def self.k = @k
  TP.each do |name, type, opts|
    define_method(name) { self.class.keep(name, **opts) }
  end
end
class Ext
  TP.each do |name, type, opts|
    define_method(name) { 2 }; Job.keep(:"x#{name}", **opts)
  end
end
j = Job.new; j.a; j.b
p Job.k, Job.k[:a].equal?(Job.k[:xa]), Job.k[:b].equal?(Job.k[:xb])
