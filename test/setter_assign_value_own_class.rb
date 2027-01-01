# The value of `obj.class.x = @n` in a program that defines a `class` of its own: obj runs once, and @n is read after it
# and after the `class` it answers.
# the class comes from a `class` of the program's own, which changes the variable
module OwnClass
  class Target
    def self.w_own=(v)
      p v
    end
  end

  class Source
    def class
      @n = 2
      Target
    end

    def me
      puts "me"
      @n = 7
      self
    end

    def go
      @n = 1
      s = self
      z = ((s.class).w_own = @n)
      p z
      @n = 1
      z = (me.class.w_own = @n)
      p z
    end
  end
  class Child < Source
  end
  Source.new.go
end

# one whose class defines none
class Plain
  def self.w_pl=(v)
    1
  end

  def me
    puts "plain"
    @n += 1
    self
  end

  def go
    @n = 1
    p(me.class.w_pl = @n)
    p((me.class).w_pl = @n)
    p @n
  end
end
Plain.new.go

# one whose own class has an accessor of the name
class Td
  def self.w_td=(v)
    nil
  end
end

class Src
  class << self
    attr_accessor :w_td
  end

  def me
    puts "src"
    @n += 1
    self
  end

  def class = Td

  def go
    @n = 1
    p(me.class.w_td = @n)
  end
end
Src.new.go
