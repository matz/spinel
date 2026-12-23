# `in nil` asks the value of a variable of a builtin's type, and a name that a
# pattern gives such a value is nil where the value is
def symbol(set)
  x = :y if set
  case x
  in Symbol | nil then :kn
  end
end
p symbol(true), symbol(false)

def time(set)
  x = Time.at(1) if set
  case x
  in Time then :time
  in nil then :nil
  end
end
p time(true), time(false)

def klass(x = nil)
  case x
  in Class | nil then 1
  else 2
  end
end
p klass, klass(String)

def forms(set)
  x = :y if set
  r = []
  r << (x in nil) << (x in Symbol | nil) << (x in nil | Symbol)
  r << (case [x, 1]
        in [nil, _] then :nil
        in [Symbol, _] then :sym
        end)
  r << (case { k: x }
        in { k: nil } then :nil
        in { k: Symbol } then :sym
        end)
  r << (case [1, x, 2]
        in [*, nil, *] then :nil
        else :none
        end)
  r << (case x
        when nil then :nil
        when Symbol then :sym
        end)
  begin
    x => nil
    r << :nil
  rescue NoMatchingPatternError
    r << :raised
  end
  r
end
p forms(true), forms(false)

def named(set)
  x = 3 if set
  a = case x
      in y then y.nil?
      end
  b = case x
      in Object => y then y ? y + 1 : :none
      end
  c = case x
      in y if y.nil? then :guard
      in Integer => y then y + 1
      end
  d = case x
      in Integer | nil => y then y.inspect
      end
  x => Object => e
  [a, b, c, d, e]
end
p named(true), named(false)

def float(set)
  x = 1.5 if set
  case x
  in nil => y then y.inspect
  in Float => y then y * 2
  end
end
p float(true), float(false)

class Holder
  attr_writer :count, :name, :at
  def count
    case @count
    in y then y.nil?
    end
  end
  def rest = [(@name in nil), (@at in nil), (@name in Symbol | nil), (@at in Time)]
end
h = Holder.new
p h.count, h.rest
h.count = 1
h.name = :n
h.at = Time.at(2)
p h.count, h.rest

# a parameter takes the nil too
def param(y, set)
  x = 3 if set
  case x
  in y then [y, y.nil?]
  end
end
def keyword(set, y: 7)
  x = 3 if set
  x => Object => y
  y.nil? ? :none : y + 1
end
p param(7, true), param(7, false), keyword(true), keyword(false)

# a parameter that a later pattern gives a value of another type keeps its own
def later(y, set)
  a = 1 if set
  b = 1.5 if set
  case a
  in y then nil
  end
  case b
  in y then nil
  end
  case [b, 1]
  in [y, _] then set
  end
end
p later(2, true)
