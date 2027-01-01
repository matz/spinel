class A
  alias invoke send
  def original = 42
  alias pick original
  alias saved pick unless ARGV.empty?
end

begin
  A.new.invoke(:saved, 1)
rescue NoMethodError => e
  p [e.name, e.args]
end
