class A
  def original = 7
  alias pick original
  alias saved pick unless ARGV.empty?
end
begin
  p A.new.send(*[:saved, 1])
rescue NoMethodError => e
  p e.name, e.args
end
