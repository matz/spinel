# A program method named like a mixin word but given keywords only (`Broadcasts.prepend(stream: …)`) mixes nothing in:
# a library's `method_defined?` guard still folds beside it (#14625)
require "json"

module Broadcasts
  def self.prepend(stream:, target:)
    stream + "/" + target
  end
end

class Article
  def after_commit
    Broadcasts.prepend(stream: "articles", target: "list")
  end
end

require "time"

puts Time.at(0).utc.iso8601
p Article.new.after_commit
