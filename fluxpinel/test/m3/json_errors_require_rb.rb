# require "json.rb" sets the error classes of json as constants too.
p require("json.rb"), require("json")
p JSON::ParserError, JSON::NestingError.superclass
