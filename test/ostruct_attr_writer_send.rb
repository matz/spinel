# A computed writer send on self reaches a subclass's writer in a program that
# loads ostruct, as in one that does not.
require "ostruct"

class Base
  def put(name, v)
    __send__("#{name}=", v)
  end
end

class Accessor < Base
  attr_accessor :title
end

class Defined < Base
  attr_reader :title
  def title=(v)
    @title = [v]
  end
end

module Named
  attr_accessor :name
end

class Included < Base
  include Named
end

a = Accessor.new
a.put("title", "t")
p a.title
d = Defined.new
d.put("title", 2)
p d.title
i = Included.new
i.put("name", :n)
p i.name
begin
  i.put("title", 1)
rescue NoMethodError => e
  puts e.message
end

def pick(i) = [Accessor.new, Included.new, OpenStruct.new(x: 0)][i]

3.times do |k|
  x = pick(k)
  begin
    p((x.title = k))
    p x.title
  rescue NoMethodError => e
    puts e.message
  end
end

def set(o, name, v) = o.__send__("#{name}=", v)

q = Accessor.new
set(q, "title", 5)
p q.title
o = OpenStruct.new
set(o, "title", 3)
set(o, "other", 4)
p o.title, o.other
