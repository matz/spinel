# freeze and frozen? of a Time, and a nil Time beside a Time.
ENV["TZ"] = "CST6"
%i[utc gmtime localtime].each do |m|
  [Time.at(1), Time.at(1).utc, Time.at(1).localtime].each do |t|
    t.freeze
    begin; m == :utc ? t.utc : m == :gmtime ? t.gmtime : t.localtime; puts "#{m} #{t.utc?} ok"; rescue => e; puts "#{m} #{t.utc?} #{e.class} #{e.message[0, 26]}"; end
  end
end
t = Time.at(1).freeze
p t.dup.frozen?, t.clone.frozen?, (t+1).frozen?, t.getutc.frozen?, Time.at(1).frozen?, t.frozen?
begin; t.localtime("+09:00"); rescue => e; p e.class; end
p t.zone == t.zone, t.to_i
def a(n) = n ? Time.at(1) : nil
x = a(false)
p x.frozen?, x.freeze, a(true).freeze.frozen?
y = [Time.at(1), 2][0]
p y.frozen?
y.freeze
p y.frozen?, y.dup.frozen?, y.clone.frozen?
begin; y.utc; rescue => e; p e.class, e.message[0, 26]; end
def f(t) = p(t.frozen?)
f(t)
f(Time.at(2))
class Stamp < Time; end
s = Stamp.at(1).freeze
p s.frozen?, s.clone.frozen?, s.dup.frozen?
begin; s.utc; rescue => e; p e.class; end
z = [Time.at(1).freeze, 1][0]
begin; z.localtime("+09:00"); rescue => e; p e.class; end
p z.frozen?, z.clone(freeze: false).frozen?, Time.at(1).freeze.clone(freeze: false).frozen?
def s(n) = n ? Stamp.at(1) : nil
[nil, "a", 1, :s].each do |v|
  begin; p Time.at(5) < v; rescue ArgumentError => e; puts e.message; end
  begin; Time.at(5) - v unless v == 1; rescue TypeError => e; puts e.message; end
end
begin; p Time.at(5) - s(false); rescue TypeError => e; puts e.message; end
p Time.at(5) - s(true)
m = s(false)
p m.respond_to?(:year), m.respond_to?(:to_a), s(true).respond_to?(:year)
a = Time.at(100)
p a.clone(freeze: true).frozen?, a.clone(freeze: false).frozen?, a.clone(freeze: nil).frozen?, a.frozen?
f = Time.at(100).freeze
p f.clone.frozen?, f.clone(freeze: true).frozen?, f.clone(freeze: false).frozen?, f.clone(freeze: nil).frozen?, f.dup.frozen?
v = ARGV.empty?
p a.clone(freeze: v).frozen?
begin; a.clone(freeze: 1); rescue ArgumentError => e; puts e.message; end
def mt(n) = n ? Time.at(1) : nil
x = mt(false)
p x.dup, x.clone, x.clone(freeze: true)
b = [f, 1][0]
p b.clone(freeze: true).frozen?, b.clone(freeze: false).frozen?, b.clone.frozen?, b.dup.frozen?
c = [Time.at(2), 1][0]
p c.clone(freeze: true).frozen?, c.clone(freeze: false).frozen?, c.clone(freeze: v).frozen?
st = Stamp.at(1)
p st.clone(freeze: true).frozen?, st.freeze.clone(freeze: false).frozen?, st.clone.frozen?, st.dup.frozen?
h = { freeze: true }
p a.clone(**h).frozen?

# a bad argument raises ahead of FrozenError, and a UTC Time asked for UTC stays as it is
def r
  p yield
rescue => e
  p e.class, e.message
end
r { Time.at(0).freeze.localtime(999999) }
r { Time.at(0).freeze.localtime("bogus") }
r { Time.at(0).freeze.getlocal(999999) }
r { Time.at(0).utc.freeze.localtime("UTC").utc? }
r { Time.at(0).utc.freeze.localtime("+00:00") }
r { Time.at(0).utc.freeze.localtime("Z").utc? }
r { Time.at(0).utc.freeze.localtime("-00:00").utc? }
r { Time.at(0).utc.freeze.localtime(0) }
r { Time.at(0).utc.freeze.utc.utc? }
r { Time.at(0).utc.freeze.localtime }
r { Time.at(0).freeze.localtime("+09:00") }
r { Time.at(0, in: "+09:00").freeze.localtime("+09:00").utc_offset }
r { Time.at(0, in: "+09:00").freeze.localtime(32400).utc_offset }
r { Time.at(0).localtime("+09:00").freeze.localtime.utc_offset }
r { Time.at(0).localtime.freeze.localtime.utc? }
r { Time.at(0).localtime.freeze.localtime(nil).utc? }
r { Time.at(0).freeze.utc }
r { Time.at(0).freeze.localtime(Object.new) }

# another class's frozen? and freeze are no Time's
class Foo
  def frozen? = :foo
  def freeze = :fz
end
class MyT < Time; end
mt = MyT.at(0)
p mt.frozen?, mt.freeze.frozen?, Time.at(0).freeze.frozen?, Foo.new.frozen?, Foo.new.freeze

# clone of a temporary keeps the frozen state
p 200.times.count { Time.at(0).freeze.clone.frozen? }

# clone takes freeze: alone, from a splat too
kw = {}
kw[ARGV.empty? ? :freez : :x] = true
r { Time.at(0).clone(**kw) }
r { Time.at(0).clone(freeze: true, **kw) }

# frozen? and freeze through super on a Time subclass, one below it and a module's
module Pm; def frozen? = super; end
module Im; def freeze = super; end
class Su < Time; def frozen? = super; def freeze = super; end
class Below < Su; end
class Pre < Time; prepend Pm; end
class Inc < Time; include Im; end
sv = [Su.utc(2000, 1, 1), 1][ARGV.size]
p sv.frozen?, sv.freeze.frozen?
p [Below.utc(2000, 1, 1), 1][ARGV.size].frozen?
p [Pre.utc(2000, 1, 1), 1][ARGV.size].frozen?
p [Inc.utc(2000, 1, 1), 1][ARGV.size].freeze.frozen?
tv = Su.utc(2000, 1, 1)
p tv.frozen?, tv.freeze.frozen?, Below.utc(2000, 1, 1).freeze.frozen?
p Pre.utc(2000, 1, 1).frozen?, Inc.utc(2000, 1, 1).freeze.frozen?
