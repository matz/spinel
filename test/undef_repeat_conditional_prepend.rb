module M
  def sum = 3
end
begin
  class C
    def sum = 1
    prepend M unless ARGV.empty?
    def self.method_undefined(name) = p(name)
    undef sum, sum
  end
  p :ok
rescue NameError => e
  p e.name
end

begin
  class Twice
    def sum = 1
    prepend M unless ARGV.empty?
    prepend M if ARGV.empty?
    def self.method_undefined(name) = p(name)
    undef sum, sum
  end
  p :ok
rescue NameError => e
  p e.name
end
