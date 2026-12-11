class LaterConn
  def restore_attribute!(name)
    __send__("#{name}=", 1)
  end

  def dispatch(name)
    __send__(name)
  end
end
