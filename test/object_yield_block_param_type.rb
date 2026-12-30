# A method the program adds to Object, called with a block on a value of a
# builtin class: the block's parameter is what the method yields, not what the
# block's body alone suggests (`v << "b"` read a String as an Array).
class Object
  def with_text
    text = +"a"
    answer = yield text
    [text, answer]
  end

  def with_list
    list = [1]
    answer = yield list
    [list, answer]
  end

  def with_table
    table = {}
    yield table
    table
  end
end

p 3.with_text { |v| v << "b" }
p((2**70).with_text { |v| v << "b" })
p true.with_text { |v| v << "b" }
p [1].with_text { |v| v << "b" }
p({ a: 1 }.with_text { |v| v << "b" })
p (1..2).with_text { |v| v << "b" }
p Time.at(0).with_text { |v| v << "b" }
p(/a/.with_text { |v| v << "b" })
p Object.with_text { |v| v << "b" }
p proc { 1 }.with_text { |v| v << "b" }
p "s".with_text { |v| v << "b" }
p :s.with_text { |v| v << "b" }
p 1.5.with_text { |v| v << "b" }
p nil.with_text { |v| v << "b" }
p 3.with_text { |v| v.concat("c", "d") }
p 3.with_list { |v| v << 2 }
p [0].with_list { |v| v << 3 }
p 3.with_table { |v| v[:k] = 1 }
p [0].with_table { |v| v["k"] = [1] }

# So are the parameters of a block handed on to a method on a builtin value...
class Object
  def seven = yield(7)
  def text_then_seven(&b)
    yield "a"
    2.seven(&b)
  end
end
"s".text_then_seven { |v| p v }
3.text_then_seven { |v| p v }

# ...of one given to a class method called on a class in a variable...
class First
  def self.with_name
    name = +"f"
    yield name
    name
  end
end

class Second
  def self.with_name
    name = +"s"
    yield name
    name
  end
end

class Only
  def self.with_label
    label = +"o"
    yield label
    label
  end
end

class OnlyBelow < Only; end

def named(k) = k.with_name { |v| v << "!" }
def labeled(k) = k.with_label { |v| v << "!" }
p named(First), named(Second), labeled(Only)
[First, Second].each { |k| p k.with_name { |v| v << "?" } }
[Only, OnlyBelow].each { |k| p k.with_label { |v| v << "?" } }

# ...and of a super's own block.
class Base
  def fill
    text = +"b"
    yield text
    text
  end
end

class Args < Base
  def fill = super() { |v| v << "x" }
end

class Bare < Base
  def fill
    super { |v| v << "y" }
  end
end
p Args.new.fill, Bare.new.fill { }

# a class in a variable, whose method yields a container
class YStore
  def self.each_pair_of(a) = yield([a], { a => 1 })
  def self.names = yield(%w[a b])
  def self.nums = yield([1, 2])
  def self.deep = yield([[1, "x"], [2, "y"]])
end
class YOther
  def self.names = yield([:q])
  def self.nums = yield([1.5])
end
k = [YStore, Dir][ARGV.size]
k.each_pair_of("z") { |x, h| p x, h, x.first.upcase, h["z"] + 1 }
k.deep { |rows| rows.each { |n, s| p n + 1, s + "!" } }
[YStore, YOther].each { |c| c.names { |x| p x.size, x.first }; c.nums { |x| p x.sum } }
o = [YOther, YStore][ARGV.size]
o.names { |x| x.each { |e| p e } }
