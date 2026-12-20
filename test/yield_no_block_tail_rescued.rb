def m49
  yield
rescue LocalJumpError
  :lje
end
p m49
p(m49 { :blk })
def m2
  yield
rescue LocalJumpError => e
  e.message
end
p m2
p(m2 { "b" })
def m3
  yield 1
rescue LocalJumpError
  2.5
end
p m3
p(m3 { |x| x * 1.5 })
def m4
  v = yield
  v
rescue LocalJumpError
  :v
end
p m4
def m5
  [yield, 1]
rescue LocalJumpError
  :arr
end
p m5
def m6 = (yield rescue :mod)
p m6
def m7
  begin
    yield
  rescue LocalJumpError
    [1, 2]
  end
end
p m7
def m8
  yield
ensure
  puts "ens"
end
begin
  m8
rescue LocalJumpError => e
  p e.class
end
