# A local stored into a dispatch table, which a define_method block in the
# same method writes as well: that write counts, so a row of Strings it
# stores is not read as an Integer.
class Tab
  def self.mk
    e = [1, 2]
    define_method(:poke) { e = ["a", "b"] }
    Tab.new.poke
    @t = [nil, nil]
    @t[0] = e
    :ok
  end

  def self.g(j) = @t[0][j]
end

Tab.mk
p Tab.g(1)
