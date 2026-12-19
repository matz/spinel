class Shelf
  def rfind
  end
end
def raises(label)
  r = begin
    yield
  rescue NoMethodError
    "NoMethodError"
  end
  puts "#{label}: #{r}"
end
raises("hash") { { a: 1, b: 2 }.rfind { |k, v| v > 0 } }
raises("shelf") { Shelf.new.rfind.inspect }
