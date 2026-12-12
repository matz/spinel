# A block_given? the program defines through alias is called from a lambda
# literal too, as it is outside one.
class K
  def custom = :aliased
  alias block_given? custom

  def run
    lambda { block_given? }.call
  end
end
p K.new.run
