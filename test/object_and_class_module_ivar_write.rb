# An instance variable in a method of a module that Object and a program
# class both include writes the receiving object's own slot.
module M
  def t
    @a = 1
    @a
  end

  def name_it(s)
    @name = s
    self
  end

  def name_of = @name

  def bump
    @n = (@n || 0) + 1
  end
end

class Object
  include M
end

class D
  include M
end

class B
end

class E < B
  include M
end

p D.new.t
p E.new.t
p Object.new.t
d = D.new
d.name_it("dee")
p d.name_of
p d.bump, d.bump
p d.instance_variables
o = Object.new
p o.name_it("oh").name_of
p o.bump
p "str".dup.t
p [1].bump

module N
  def w
    @w = :x if ARGV.size > 99
    @w
  end
end
class Object
  include N
end
class F
  include N
end
p F.new.w
p 3.w
