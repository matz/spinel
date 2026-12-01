# With json/add loaded: a Coder (strict) still refuses a Regexp, and an
# exception class with its own #to_json answers by it, ahead of
# json/add/exception's.
require "json"
require "json/add/regexp"
require "json/add/exception"
class AppError < StandardError
  def to_json(*) = '"app"'
end
begin
  JSON::Coder.new.dump(/x/)
rescue JSON::GeneratorError => e
  p e.message
end
p JSON.generate(/x/)
p JSON.generate([AppError.new("x")]), AppError.new("x").to_json
p JSON.generate([RuntimeError.new("y")])
