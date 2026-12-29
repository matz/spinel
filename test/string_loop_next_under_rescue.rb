# `next` in a String's own loop leaves that turn only: the rescue or ensure
# of the method around the loop, and its $!, stay as they were.
def rescued(text)
  text.each_line { |line| next if line == "\n" }
  text.each_char { |ch| next if ch == "\n" }
  text.each_byte { |byte| next if byte == 10 }
  text.each_codepoint { |cp| next if cp == 10 }
  text.each_grapheme_cluster { |g| next if g == "\n" }
rescue ArgumentError
  puts "wrong"
end

def lines_rescued(text)
  text.each_line { |line| next if line == "\n" }
rescue ArgumentError
  puts "wrong"
end

def index_rescued(list)
  list.each_index { |i| next if i < 2 }
rescue ArgumentError
  puts "wrong"
end

def lazy_rescued(list)
  list.lazy.map { |x| x + 1 }.each { |x| next if x < 9 }
rescue ArgumentError
  puts "wrong"
end

def zip_rescued(list)
  list.zip([4, 5, 6]) { |a, b| next if a < b }
rescue ArgumentError
  puts "wrong"
end

def outer(name)
  yield
  raise name
rescue RuntimeError => e
  puts "rescued #{e.message}"
end

outer("string") { rescued("\n\n") }
outer("line") { lines_rescued("\n\n") }
def boxed_rescued(value)
  value.each_line { |line| next if line == "\n" }
  value.each_char { |ch| next if ch == "\n" }
  value.each_byte { |byte| next if byte == 10 }
  value.each_codepoint { |cp| next if cp == 10 }
  value.each_grapheme_cluster { |g| next if g == "\n" }
  value.scan("\n") { |m| next if m == "\n" }
rescue NoMethodError
  puts "no method"
end
outer("boxed String") { boxed_rescued("\n\n") }
outer("boxed Integer") { boxed_rescued(7) }
outer("index") { index_rescued([1, 2, 3]) }
outer("lazy") { lazy_rescued([1, 2, 3]) }
outer("zip") { zip_rescued([1, 2, 3]) }

# a raise after the loop still reaches the method's own rescue
def raises_after(text)
  text.each_line { |line| next if line == "\n" }
  raise ArgumentError, "after"
rescue ArgumentError => e
  puts "own #{e.message}"
end
raises_after("\n\n")

# under an ensure the loop goes on, and so does the code after it
def ensured(text)
  seen = []
  begin
    text.each_line do |line|
      next if line == "\n"
      seen << line.chomp
    end
    seen << "done"
  ensure
    puts "ensure"
  end
  seen
end
p ensured("a\n\nb\n")

# in a rescue body, $! is still the exception being handled
def handling(text)
  raise "first"
rescue
  text.each_char { |ch| next if ch == "a" }
  puts $!.message
end
handling("aab")

# frames opened inside the block are the ones a next or break leaves
def inside(text)
  seen = []
  text.each_char do |ch|
    begin
      next if ch == "a"
      break if ch == "d"
      raise ch
    rescue RuntimeError => e
      seen << e.message
      next
    ensure
      seen << "e"
    end
  end
  raise "end"
rescue RuntimeError => e
  seen << e.message
end
outer("inside") { p inside("abcde") }

# the value of the inner next is not the outer block's
p([1, 2].map { |x| "ab".each_char { |ch| next 5 if ch == "a" }; x * 10 })

# with a redo
def again(text)
  tries = 0
  text.each_char do |ch|
    tries += 1
    redo if tries == 1
    next if ch == "a"
  end
  puts tries
rescue ArgumentError
  puts "wrong"
end
outer("redo") { again("ab") }

def boxed_again(value)
  tries = 0
  value.each_byte do |byte|
    tries += 1
    redo if tries == 1
    next if byte == 97
  end
  puts tries
rescue NoMethodError
  puts "no method"
end
outer("boxed redo") { boxed_again("ab") }
outer("boxed redo Integer") { boxed_again(7) }
