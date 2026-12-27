# A boxed object whose #to_path answers no String, in a path slot: the
# TypeError names what #to_path answered, as CRuby's does.
class IntPath
  def to_path = 1
end
class NilPath
  def to_path = nil
end
class GoodPath
  def to_path = "/nonexistent/spinel_to_path"
end
h = { k: IntPath.new, n: NilPath.new, g: GoodPath.new, j: [] }
[:k, :n].each do |key|
  p File.exist?(h[key])
rescue TypeError => e
  puts e.message
end
p File.exist?(h[:g])
