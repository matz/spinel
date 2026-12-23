# module_function written inside a plain begin applies to the defs after
# it, a def under a run-time condition among them.
module M
  begin module_function end
  if ENV["SPINEL_TEST_NEVER_SET_EITHER"]
    def m = 2
  end
  if ARGV.empty?
    def n = 3
  end
  def o = 4
end
begin
  p M.m
rescue NoMethodError => e
  p e.message
end
p M.n
p M.o
class User
  include M
  def go = n
end
p User.new.go
