# A send on an object in a method that runs before the top-level def it
# names, by a literal name and by a computed one.
class Item; end
def by_literal = Item.new.send(:shared, 2)
def by_name(n) = Item.new.send(n.reverse, 1)
def try
  p yield
rescue NoMethodError => e
  p e.class
end
try { by_literal }
try { by_name("derahs") }
def shared(a) = [:shared, a]
try { by_literal }
try { by_name("derahs") }
public :shared
try { by_literal }
try { by_name("derahs") }
