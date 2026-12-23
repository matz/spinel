# A program with a place that spinel refuses: a singleton class as an
# object. With `xpin compile --select`, the interpreter runs the call on
# the singleton class, with the self and the locals of its place. The
# interpreter alone has the methods that the call defines, so the code
# that calls them is in plugins/settings.rb.

class Config
  # the way of Sinatra: a class method for each setting
  def self.set(option, value)
    singleton_class.class_eval do
      define_method(option) { value }
      define_method("#{option}?") { !!value }
    end
    self
  end

  def settings = self.class
end

class Site < Config
end

Config.set(:title, "Blog")
Site.set(:port, 4567).set(:debug, false)
Site.set(:tags, %w[a b])
Site.set(:limits, { "posts" => 20 })
load File.join(__dir__, "../plugins/settings.rb")
