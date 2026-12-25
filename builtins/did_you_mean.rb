# original_message, which did_you_mean gives these four classes (and their
# subclasses) before a program starts: the message with no "Did you mean?",
# which is to_s here. activesupport's safe_constantize reads it.
class NameError
  def original_message = to_s
end

class KeyError
  def original_message = to_s
end

class NoMatchingPatternKeyError
  def original_message = to_s
end

class LoadError
  def original_message = to_s
end
