# A block a method hands on to `o.instance_exec(&b)`, o of several classes,
# written in a method of a class: its self is o. It was typed as the class
# the block is written in, and the C did not compile.
class Dsl
  def name = "dsl"
  def run(o, *a, &b) = o.instance_exec(*a, &b)
  def on(o, &b) = o.instance_eval(&b)
  def go = [run("s", 1) { |i| upcase * (i + 1) }, run([1], 2) { |i| push(i) }, run(:k, 0) { |i| length + i }]
  def written = [run("s", 1) { |i| self.class }, run(3, 1) { |i| self + i }]
  def evaled = [on("abc") { self.reverse }, on([2, 1]) { self.sort }]
end
p Dsl.new.go, Dsl.new.written, Dsl.new.evaled

# a class among the receivers answers by its own side
class Closed
  class << self
    attr_accessor :shade
    def tone = "t"
  end
end
def ex(k, &b) = k.instance_exec(2, &b)
ex(5) { |n| p n }
ex(Closed) { |n| self.shade = n; p shade, tone }
