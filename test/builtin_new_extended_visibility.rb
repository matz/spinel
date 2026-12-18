module Constructor
  private
  def new
    :custom
  end
end
class Hash
  extend Constructor
end
def check
  p Hash.new
rescue NoMethodError => e
  p e.name
end
check
class Hash
  public_class_method :new
end
check
