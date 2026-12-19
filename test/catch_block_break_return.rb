# A `break` in a catch's block leaves the catch with its value, and a `return`
# there leaves the method; either way the catch's entry is gone. The break
# raised LocalJumpError, and the return left the entry behind: a later
# `throw` to its tag longjmped into the finished method, and a method that
# returned this way in a loop ran the catch stack out (SystemStackError).

p(catch(:a) { break 4 })
p(catch(:a) { break })
r = catch(:a) do
  [1, 2, 3].each { |i| break if i == 2 }
  break :out
end
p r
p(catch(:a) { begin; break 7; ensure; puts "ensure"; end })
p([1, 2, 3].map { |i| catch(:a) { break i * 2 if i.odd?; i } })
p(catch(:o) { catch(:i) { break 5 } + 1 })

def leave(n)
  catch(:q) { return n }
  0
end
p leave(9)
def leave_through_ensure
  catch(:q) do
    begin
      return 1
    ensure
      puts "ensure"
    end
  end
  2
end
p leave_through_ensure
def leave_from_block
  catch(:q) { [1, 2].each { |i| return i * 3 if i == 2 } }
  0
end
p leave_from_block
2000.times { |i| leave(i) }
begin
  throw :q, 1
rescue UncaughtThrowError => e
  p e.message
end
p(catch(:q) { leave(1); throw :q, :live })
