# `o.x += v` whose reader and writer both go to a method_missing: the hook takes
# what the operator answers.

class A
  def tagged = "a"
  def only_a = 1
end

class B
  def tagged = "b"
  def only_b = [:b]
  def +(other) = other
end

class C
  def tagged = 3
end

class Recorder
  def initialize = @log = []

  def method_missing(name, *args)
    @log << args[0] unless args.empty?
    B.new
  end

  def respond_to_missing?(name, all = false) = true
  def log = @log.map { |x| x.tagged }
end

r = Recorder.new
r.x += C.new
r.y += A.new
p r.log
