class AildBase
  module Helpers
    def ssl? = scheme == "https"
    def scheme = "https"
  end
  include Helpers
  def react = "base react"
  def deny = "denied"
  def self.kind = "base kind"
  def self.other = "other kind"
end
