class AildWatch
  def self.method_added(name) = (@seen ||= []) << name
  def self.seen = @seen
  def one = 1
  def freeze = super
end
class AildBase
  SCHEMES = %w[http https].freeze
  module Helpers
    def ssl? = scheme == "https"
    def scheme = "https"
  end
  class << self
    attr_accessor :filter
  end
  self.filter = lambda { |s| AildWatch.seen.include?(s) }
  include Helpers
  def react = "base react"
  def deny = "denied"
  def self.kind = "base kind"
  def self.other = "other kind"
  require_relative "after"
end
