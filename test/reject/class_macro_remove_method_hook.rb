# A macro that removes a method where a method_removed of the program's runs:
# the rest of the macro reads what the hook wrote.
class Config
  @flag = false
  def self.method_removed(name) = @flag = true

  def self.setting(name)
    remove_method(name) if method_defined?(name)
    define_method(:hook_seen) { true } if @flag
    define_method(name) { 1 }
  end

  def port = 0
  setting :port
end
p Config.new.respond_to?(:hook_seen)
