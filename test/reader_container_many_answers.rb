# An Array stored in a container that a method answers in more than 16 places.
class Box
  def initialize = @rows = {}
  def rows(k)
    case k
    when 1 then @rows
    when 2 then @rows
    when 3 then @rows
    when 4 then @rows
    when 5 then @rows
    when 6 then @rows
    when 7 then @rows
    when 8 then @rows
    when 9 then @rows
    when 10 then @rows
    when 11 then @rows
    when 12 then @rows
    when 13 then @rows
    when 14 then @rows
    when 15 then @rows
    when 16 then @rows
    when 17 then @rows
    else @rows
    end
  end
  def push(k, v) = @rows[k] << v
end
a = [1]
b = Box.new
b.rows(3)[:x] = a
b.push(:x, "s")
p a

class Lazily
  def lines(k)
    case k
    when 1 then @lines ||= {}
    when 2 then @lines ||= {}
    when 3 then @lines ||= {}
    when 4 then @lines ||= {}
    when 5 then @lines ||= {}
    when 6 then @lines ||= {}
    when 7 then @lines ||= {}
    when 8 then @lines ||= {}
    when 9 then @lines ||= {}
    when 10 then @lines ||= {}
    when 11 then @lines ||= {}
    when 12 then @lines ||= {}
    when 13 then @lines ||= {}
    when 14 then @lines ||= {}
    when 15 then @lines ||= {}
    when 16 then @lines ||= {}
    when 17 then @lines ||= {}
    else @lines ||= {}
    end
  end
  def append(k, v) = @lines[k] << v
end
c = [2]
l = Lazily.new
l.lines(3)[:y] = c
l.append(:y, "t")
p c
