class First
  X = 1
end
class Second
  X = 2
end
k = ARGV.empty? ? First : Second
begin
  p k::X
rescue NameError
  p :early
end
class First
  private_constant :X
end
begin
  p k::X
rescue NameError
  p :private
end
class First
  public_constant :X
end
p k::X
