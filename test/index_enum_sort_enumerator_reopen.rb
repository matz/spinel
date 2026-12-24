class Enumerator
  def sort = [:mine]
end
def params = ["b", "a", "c", "a"]
p params.each.with_index.sort { |a, b| b <=> a }
