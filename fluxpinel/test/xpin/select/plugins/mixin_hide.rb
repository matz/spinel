# A prepend of a method that the compiled class has: an error.
module Quiet
  def title = super.downcase
end
Page.first(Quiet)
