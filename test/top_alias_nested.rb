def top(x = 0)
  p __callee__
  x
end
alias second top
p second(top(23))
def helper(v = raise("bad")) = __callee__
alias aka helper
begin
  aka
rescue RuntimeError
  p helper(1)
end
args = [13]
p second(*args)
