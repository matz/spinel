module Constants
  def const_missing(name)
    super
  end
  singleton_class.prepend(Constants)
end
