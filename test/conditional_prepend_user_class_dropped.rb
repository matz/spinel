module M; def f = 2; end
class A
  def f = 1
  prepend M if ARGV.empty?
end
p A.new.f
