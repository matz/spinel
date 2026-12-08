# Object#method on an instance of a subclass of Hash, Array or String, for a
# name the builtin class does not define and the class's respond_to_missing?
# answers true for: a Method whose call goes to method_missing, as for a plain
# class (ActiveSupport::OrderedOptions#method(:blah=)). A name the builtin
# defines is the builtin's method; a name respond_to_missing? refuses raises
# NameError.
class Options < Hash
  def []=(key, value)
    super(key.to_sym, value)
  end

  def [](key) = super(key.to_sym)

  def method_missing(name, *args)
    if name.end_with?("=")
      self[name.name.chomp("=")] = args.first
    else
      self[name.name]
    end
  end

  def respond_to_missing?(name, include_private) = true
end

class H < Hash
  def method_missing(m, *args) = [:mm, m, args]
  def respond_to_missing?(name, include_private) = name.to_s.start_with?("ok")
end

class A < Array
  def method_missing(m, *args) = [:mm, m, args]
  def respond_to_missing?(name, include_private) = name.to_s.start_with?("ok")
end

class S < String
  def method_missing(m, *args) = [:mm, m, args]
  def respond_to_missing?(name, include_private) = name.to_s.start_with?("ok")
end

o = Options.new
p o.respond_to?(:blah), o.respond_to?(:blah=)
p o.method(:blah=).call(42)
p o.method(:blah).call

h = H.new
h[:a] = 1
a = A.new([1, 2])
s = S.new("ab")
p h.method(:size).call, h.method(:keys).call, h.method(:ok_x).call(1, 2)
p((h.method(:nope) rescue $!.class))
p a.method(:size).call, a.method(:first).call, a.method(:ok_y).call
p((a.method(:nope) rescue $!.class))
p s.method(:upcase).call, s.method(:ok_z).call(3)
p((s.method(:nope) rescue $!.class))
m = h.method(:ok_q)
p m.name, m.arity, m.owner
