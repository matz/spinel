# a method's name or body picked out of a literal
class Recorder
  def tag = :tag
  define_method(:frozen_now, [Object.instance_method({ "a" => :frozen?, "b" => :x }["a"]), :s][0])
  define_method([:nil_now, 1].first, Object.instance_method([:x, :frozen?].last))
  define_method(:tag2, { a: instance_method(:tag), b: 1 }.fetch(:a))
  define_method(:tag3, [1, instance_method((1; :tag))].at(-1))
  define_method(:five, [proc { 5 }, 6][0])
end
r = Recorder.new
p r.frozen_now, r.nil_now, r.tag2, r.tag3, r.five
p r.method([:tag, :five][0]).call, r.public_method({ x: :five }[:x]).call
r.define_singleton_method(:six, [proc { 6 }, 1][0])
p r.six
p Recorder.instance_method([[:tag, 1], 2][0][0]).bind(r).call
begin
  p r.method([:tag, :nope][1])
rescue NameError => e
  puts e.message[/undefined method 'nope'/]
end
