# `include X unless include?(X)` in an included hook takes X once, also in a program
# whose use of Gem brings in Gem::Specification, which has an include? of its own
module Fragments
  def self.included(base); base.class_eval do
    def fragment = :fragment
  end; end
end
module Caching
  def self.included(base); base.class_eval do
    include Fragments unless include?(Fragments)
  end; end
end
class Api
  include Caching
end
class Page
  include Fragments
  def fragment = :mine
end
class Sub < Page
  include Caching
end
p Api.new.fragment, Page.new.fragment, Sub.new.fragment
p Api.include?(Fragments), Api.ancestors.take(3)
p Gem::Version.new("1.10") > Gem::Version.new("1.9")
p Gem::Specification.respond_to?(:find_by_name)
