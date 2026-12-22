# A yield whose block ends in a begin (no rescue) around a call that raises
# or answers nothing: the begin hands on what the call does.
def raises(label)
  r = begin
    yield
  rescue NoMethodError
    "NoMethodError"
  end
  p [label, r]
end
raises("hash") { begin { a: 1, b: 2 }.rfind { |k, v| v > 0 } end }
raises("ensure") { begin { a: 1 }.rfind { |k, v| v } ensure puts "e" end }
raises("puts") { begin puts "x" end }

def quiet
  r = begin
    yield
  rescue NoMethodError
    "NoMethodError"
  end
end
quiet { begin { a: 1 }.rfind { |k, v| v } end }
puts "done"
