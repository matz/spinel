# What an object knows of the accessors its method gave it, before the statement has run and after: respond_to?, the
# lists of methods, the errors, dup and clone, Marshal, a frozen object.
class S
  def scan
    class << self
      attr_accessor :ks
      private :ks, :ks=
      attr_reader :rd
      attr_writer :wr
    end
    self.ks = [1]
    self.ks += [2]
    self.wr = 5
    @rd = 6
    [ks, rd, self.ks, send(:ks), instance_variables]
  end
  def ask = [respond_to?(:ks), respond_to?(:ks, true), respond_to?(:rd), respond_to?(:wr=), respond_to?(:wr)]
  def bare = ks
end
class Sub < S; end
def t
  yield
rescue NoMethodError, TypeError, NameError => e
  puts "#{e.class}: #{e.message.sub(/0x\h+/, 'XX')}"
end
[S, Sub].each do |k|
  s = k.new
  p s.ask, s.singleton_methods, s.methods(false)
  t { s.bare }; t { s.ks }; t { s.rd }; t { s.wr = 1 }; t { s.send(:ks) }; t { s.public_send(:ks) }
  p s.scan, s.scan
  p s.ask, s.singleton_methods.sort, s.methods(false).sort, s.private_methods(false).sort, s.bare
  p s.methods.include?(:rd), s.public_methods(false).include?(:rd), k.method_defined?(:rd), k.instance_methods(false).sort
  t { s.ks }; t { s.ks = 1 }; t { p s.rd }; t { p(s.wr = 9) }; t { p s.send(:ks) }; t { s.public_send(:ks) }; t { s.wr }
  t { p s.method(:rd).call }
  d = s.dup; c = s.clone
  t { d.rd }; t { p c.rd }; p d.ask, c.ask
  t { Marshal.dump(s) }; t { p Marshal.dump(d).size > 3 }
  o = k.new
  p o.ask
  p s.inspect.sub(/0x\h+/, 'XX')
  begin; s.rd(1); rescue ArgumentError => e; puts e.message; end
end
