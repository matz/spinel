# Methods of a `class X < Struct` base, run on the classes X.new(...) makes:
# members, values, self.class.members, send("#{key}=") and self[key] = value
# with a Symbol or String key.
class Opts < Struct
  def each
    members.each { |key| yield(key.to_sym, send(key)) }
  end

  def update(h)
    h.each { |k, v| send(:"#{k}=", v) unless v.nil? }
    self
  end

  def keys
    members.reject { |m| send(m).nil? }
  end

  def vals
    values
  end

  def value?(v)
    values.include?(v)
  end

  def store(k, v)
    self[k] = v
  end

  def set(k, v)
    send("#{k}=", v)
  end

  def mems
    self.class.members
  end
end

class ReqOpts < Opts.new(:timeout, :proxy); end
SslOpts = Opts.new(:verify, :ca_file, :depth)

r = ReqOpts.new
r.update(timeout: 5)
p r.keys, r.vals, r.value?(5), r.mems
r.store(:proxy, "p")
r.store("timeout", 7)
r.each { |k, v| p [k, v] }

s = SslOpts.new(true)
s.store(:depth, 3)
s.set("ca_file", "ca.pem")
p s.vals, s.mems, s.keys
begin
  s.store(:nope, 1)
rescue NameError => e
  p e.class, e.message
end

P = Struct.new(:x, :y) do
  def mems
    self.class.members
  end
end
p P.new(1, 2).mems

D = Data.define(:w, :h) do
  def mems
    self.class.members
  end
end
p D.new(1, 2).mems

class Plain
  def mems
    self.class.members
  end
end
begin
  Plain.new.mems
rescue NoMethodError => e
  p e.class, e.message, e.receiver
end
