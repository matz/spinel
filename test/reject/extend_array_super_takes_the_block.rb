# spinel: reject-unsupported: here it is the receiver of `each` with a block, which the super of the module's method would pass on
# The block of the call is not handed to the super.
module M
  def each
    super
  end
end
a = [1, 2]
a.extend(M)
a.each { |v| puts v }
