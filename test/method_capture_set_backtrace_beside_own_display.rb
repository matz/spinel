# spinel: share
# Where the program has a display of its own, x.display(*args) calls it with
# each count it takes, and e.method(:set_backtrace) is the exception's.
class Card
  def display(width = 1) = [:card, width]
end

def show(x, *args) = x.display(*args)
def mark(e, lines) = e.method(:set_backtrace).call(lines)

card = [Card.new, 1][ARGV.size]
p show(card), show(card, 7)
begin
  show(card, 1, 2)
rescue ArgumentError => e
  p e.message, mark(e, ["card.rb:1"]), e.backtrace
end
