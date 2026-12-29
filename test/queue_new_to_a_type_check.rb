class BadInt
  def to_a
    42
  end
end

class BadNil
  def to_a
    nil
  end
end

class BadHash
  def to_a
    { a: 1 }
  end
end

class Good
  def to_a
    [10, 20]
  end
end

class PrivToA
  private

  def to_a
    [1]
  end
end

class OnlyToAry
  def to_ary
    [1, 2]
  end
end

class NoToA
end

class SubAry < Array
  def to_a
    42
  end
end

class RetSubAry
  def to_a
    SubAry[7, 8]
  end
end

class MyEnum
  include Enumerable

  def each
    yield 11
    yield 22
  end
end

class BadArity
  def to_a(x)
    [x]
  end
end

S = Struct.new(:a, :b)
D = Data.define(:a, :b)

class StructBad < Struct.new(:a)
  def to_a
    42
  end
end

def drain(q)
  out = []
  out << q.pop until q.empty?
  out
end

[
  BadInt.new,
  BadNil.new,
  BadHash.new,
  Good.new,
  PrivToA.new,
  OnlyToAry.new,
  NoToA.new,
  SubAry[3, 4],
  RetSubAry.new,
  MyEnum.new,
  BadArity.new,
  S.new(5, 6),
  D.new(5, 6),
  StructBad.new(1),
  nil,
  99,
  "abc",
  true,
  false,
  1..2,
  { x: 1 }
].each do |v|
  begin
    p [:poly_ok, v.class, drain(Queue.new(v))]
  rescue => e
    p [:poly_err, v.class, e.class, e.message]
  end
end

begin
  p [:direct_badint_ok, drain(Queue.new(BadInt.new))]
rescue => e
  p [:direct_badint_err, e.class, e.message]
end

begin
  p [:direct_badnil_ok, drain(Queue.new(BadNil.new))]
rescue => e
  p [:direct_badnil_err, e.class, e.message]
end

begin
  p [:direct_badhash_ok, drain(Queue.new(BadHash.new))]
rescue => e
  p [:direct_badhash_err, e.class, e.message]
end

begin
  p [:direct_thread_q_ok, drain(Thread::Queue.new(BadInt.new))]
rescue => e
  p [:direct_thread_q_err, e.class, e.message]
end

cls = rand < 0 ? Array : Queue
p [:dyn_ok, drain(cls.new(Good.new))]
begin
  cls.new(BadInt.new)
rescue => e
  p [:dyn_err, e.class, e.message]
end
