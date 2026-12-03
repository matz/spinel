# An assignment `self.w = v` answers v, whatever `w=` returns, also where a
# subclass overrides the writer with a body answering another kind; and an
# attr_writer a subclass overrides runs the override on the subclass's
# instance.

class Opt; end

class Base
  def w=(v)
    v
  end
  def set = (self.w = Opt.new)
  def set_ary
    x = (self.w = [1])
    x
  end
end

class Other < Base
  def w=(v)
    :ignored
  end
end

p Other.new.set.class
p Base.new.set.class
p Other.new.set_ary
p Base.new.set_ary

class NilBase
  def w=(v)
    nil
  end
  def set = (self.w = Opt.new)
end

class IntOther < NilBase
  def w=(v)
    5
  end
end

p IntOther.new.set.class
p NilBase.new.set.class

class AttrBase
  attr_accessor :w
  def set = (self.w = Opt.new)
  def set_int
    self.w = 7
    nil
  end
end

class AttrOther < AttrBase
  def w=(v)
    puts "AttrOther#w="
    :ignored
  end
end

p AttrOther.new.set.class
p AttrBase.new.set.class
o = AttrOther.new
o.set_int
p o.w
b = AttrBase.new
b.set_int
p b.w
