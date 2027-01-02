# A method's own block in a lazy stage: the source and the stage arguments run ahead of the nil's error, and a search stops
# at the item it finds
def message
  yield
rescue StandardError => e
  e.message
end
def source = (puts "source"; [1, 2])
def raises = (raise "from the source")
def has(e, &b) = e.lazy.map(&b).include?(4)
def at(e, &b) = e.lazy.select(&b).find_index(4)
def held(e, &b)
  l = e.lazy.map(&b)
  l.member?(6)
end
def mapped(&b) = source.lazy.map(&b).to_a
def taken(&b) = source.lazy.take((puts "count"; 1)).map(&b).to_a
def failed(&b) = raises.lazy.map(&b).to_a
p has(1..) { |x| x * 2 }
p message { has([1]) }
p at(1..) { |x| x.even? }
p message { at([1]) }
p held(1..) { |x| x * 2 }
p message { held([1]) }
p mapped { |x| x + 1 }
p message { mapped }
p taken { |x| x + 1 }
p message { taken }
p message { failed { |x| x } }
p message { failed }
none = nil
p message { source.lazy.map(&none).to_a }
