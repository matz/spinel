# Reopened MatchData operators ([], ==, <=>, ===, +, hash, eql?) dispatch
# on direct MatchData / $~ values, self inside MatchData, case/when, and
# boxed containers, and recover cleanly after a raised exception inside an
# operator hook, while unmatched nil receivers keep NilClass behavior.

class MatchData
  def [](*args)
    "aref:#{args.inspect}"
  end

  def ==(other)
    raise "eq_boom" if other.equal?(:boom)
    return true if other == :yes
    return false if other == :no
    "eq:#{other.class}"
  end

  def <=>(other)
    7
  end

  def ===(other)
    self == other
  end

  def +(other)
    "plus:#{other}"
  end

  def hash
    42
  end

  def eql?(other)
    other.is_a?(MatchData)
  end

  def ne_self(other)
    self != other
  end

  def self_nil_hash
    [self == nil, self != nil, self == {a: 1}, self != {a: 1}]
  end
end

/(?<k>a)/ =~ "a"
p $~[0], $~[:k], $~[0, 1], $~[0..0]

m = /a/.match("a")
m2 = /b/.match("b")
miss = /z/.match("a")

p m[0], m&.[](0), miss&.[](0)
p (m == m2), (m != m2), (m == nil), (m == 1)
p (miss == nil), (miss != nil), (miss == m), (miss != m)
p (if m == m2 then :truthy else :falsy end)
p (m <=> m2), (m === :yes), (m === :no)
p m.ne_self(:yes), m.ne_self(:no)
p m.self_nil_hash
p [nil == nil, nil == m, nil == miss]
p (case :yes; when m then :direct_hit; else :direct_miss; end)
p (case :no; when m then :direct_hit; else :direct_miss; end)
p m.hash, m.eql?(m2), m.eql?(1), miss.eql?(nil), miss.eql?(m)

arr = [m, miss]
p arr[0][0]
p (arr[0] == m2), (arr[0] != m2), (arr[0] == 1), (arr[1] == nil), (arr[1] != nil)
p (arr[0] <=> m2), (arr[0] === :yes), (arr[0] === :no)
p (case :yes; when arr[0] then :boxed_hit; else :boxed_miss; end)
p arr[0].hash, arr[0].eql?(m2), arr[0].eql?(1), arr[1].eql?(nil)

# Raising inside a reopened operator hook must unwind the re-entry guard
begin
  arr[0] == :boom
rescue => e
  puts e.message
end
p (arr[0] == m2), (arr[0] + 1)

/z/ =~ "a"
begin
  $~[0]
rescue NoMethodError => e
  p e.class
end
begin
  miss[0]
rescue NoMethodError => e
  p e.class
end
