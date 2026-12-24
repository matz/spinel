# nil in a variable of a builtin's type matches a module that Object or
# NilClass includes, in case/when and case/in as in is_a?
module Tag; end
class Object; include Tag; end
module OnlyNil; end
class NilClass; include OnlyNil; end
module OnlySym; end
class Symbol; include OnlySym; end

class Slot
  def set_proc = @proc = proc { 1 }
  def set_re = @re = /a/
  def set_big = @big = 2**70

  def tags
    a = case @proc
        when Tag then :tag
        else :else
        end
    b = case @re
        when Rational, Tag then :tag
        else :else
        end
    c = case @big
        when Tag then :tag
        else :else
        end
    [a, b, c]
  end

  def only_nil
    a = case @proc
        when OnlyNil then :nil
        else :else
        end
    b = case @re
        in OnlyNil then :nil
        else :else
        end
    [a, b]
  end
end
s = Slot.new
p s.tags, s.only_nil
s.set_proc
s.set_re
s.set_big
p s.tags, s.only_nil

def symbol(set)
  x = :s if set
  w = case x
      when OnlySym then :sym
      when OnlyNil then :nil
      end
  i = case x
      in OnlySym then :sym
      in OnlyNil then :nil
      end
  t = case x
      when Tag then 1
      else 0
      end
  [w, i, t, (x in Tag), (x in Object), (x in Kernel), (x in BasicObject), (x in Comparable), x.is_a?(Tag)]
end
p symbol(false), symbol(true)

def time(set)
  x = Time.at(0) if set
  w = case x
      when OnlyNil then :nil
      when Tag then :tag
      end
  [w, (x in Tag), (x in Object), (x in Comparable), (x in OnlyNil)]
end
p time(false), time(true)

def string(set)
  x = "s" if set
  w = case x
      when Tag then 1
      else 0
      end
  [w, (x in Tag), (x in OnlyNil), (x in Kernel), (x in Comparable)]
end
p string(false), string(true)

def array(set)
  x = [1] if set
  w = case x
      when Tag then 1
      else 0
      end
  [w, (x in Tag), (x in OnlyNil), (x in Object), (x in Enumerable)]
end
p array(false), array(true)

def hash(set)
  x = { a: 1 } if set
  w = case x
      when Tag then 1
      else 0
      end
  [w, (x in Tag), (x in OnlyNil), (x in Object), (x in Enumerable)]
end
p hash(false), hash(true)

def integer(set)
  x = 3 if set
  w = case x
      when OnlyNil then :nil
      when Tag then :tag
      end
  [w, (x in Tag), (x in OnlyNil), (x in Object), (x in Comparable)]
end
p integer(false), integer(true)

def klass(x = nil)
  w = case x
      when OnlyNil then :nil
      when Tag then :tag
      end
  i = case x
      in OnlyNil | Class then 1
      else 2
      end
  [w, i, (x in Tag), (x in OnlySym), (x in OnlyNil)]
end
p klass, klass(String)
