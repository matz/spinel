module Last
  def self.made
    require_relative "user"
    User.new
  end
end
