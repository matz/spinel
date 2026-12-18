# A class method call that `defined?` of the same call guards (the then arm
# of an if or ternary, the right of a `&&`) runs only where the class
# answers it, so one no class method answers is a NoMethodError there that
# never runs, though a definer in some method body (define_method here) might
# make methods at run time: Rails' `defined?(Rails.root) ? ... : identifier`
# in a program that loads no railties.
module Rails
  module HTML; end
end

class Builder
  def self.make = define_method(:hi) { :hi }
end
Builder.make

class Template
  def identifier = "app/views/x"

  def short_identifier
    @short_identifier ||= defined?(Rails.root) ? identifier.delete_prefix("#{Rails.root}/") : identifier
  end

  def logger = (defined?(Rails.logger) && Rails.logger) ? Rails.logger : :stderr

  def env
    if defined?(Rails.env)
      Rails.env
    else
      "development"
    end
  end
end

t = Template.new
p t.short_identifier, t.logger, t.env, Builder.new.hi
p defined?(Rails.root)
