# A class-level accessor read without a receiver in a block that may run under
# another self: what it answers is called, so its methods are written out.
class Settings
  def lobby? = true
  def limit = 20
end

class App
  @settings = Settings.new
  class << self
    attr_reader :settings
    attr_accessor :page
  end
  self.page = Settings.new

  def self.route(&block) = @route = block
  def self.run = @route.call
  def self.on(other) = other.instance_exec(&@route)

  route do
    puts settings.lobby?
    found = page
    puts found.limit
  end
end

App.run
App.on(App)
