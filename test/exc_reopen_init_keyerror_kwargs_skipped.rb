class StandardError
  def initialize(msg = "reopened")
    @tag = :re
    super(msg)
  end
  def tag = @tag
end
begin; raise KeyError.new("k", receiver: {}, key: 1); rescue => e; p [e.message, e.key, e.tag]; end
begin; raise NameError.new("n", :foo); rescue => e; p [e.message, e.name, e.tag]; end
