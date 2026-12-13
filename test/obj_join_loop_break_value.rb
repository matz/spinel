# A Kernel#loop whose breaks answer objects of two subclasses of one class
# that another value joins: the loop's value holds each.
class Card
  def initialize(n) = @n = n
  def name = "card#{@n}"
end
class Ace < Card
  def name = "ace#{@n}"
end
class King < Card
  def name = "king#{@n}"
end
def pick(i) = i.odd? ? Ace.new(i) : King.new(i)
def draw(i)
  loop do
    break Ace.new(i) if i.odd?
    break King.new(i)
  end
end
puts draw(1).name, draw(2).name
