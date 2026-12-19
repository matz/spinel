# spinel: reject-unsupported: a reopened Object#freeze with a parameter is not supported on a boxed receiver
class Object
  def freeze(x = 7)
    super()
    x
  end
end
class K; end
p [K.new, 1].first.freeze
