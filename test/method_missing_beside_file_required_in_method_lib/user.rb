module User
  def self.later
    require_relative "conv"
    :loaded
  end

  class Hook
    def method_missing(name, *args) = "missing #{name} #{args}"
    def respond_to_missing?(*) = false
    def run = conv(5)
  end

  class Plain
    def run = conv(6)
  end
end
