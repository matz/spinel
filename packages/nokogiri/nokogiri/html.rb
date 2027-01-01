# coding: utf-8
# frozen_string_literal: true

require_relative "html4"

module Nokogiri
  # Alias for Nokogiri::HTML4
  HTML = Nokogiri::HTML4

  # spinel: a def (the gem binds Nokogiri.method(:HTML4) with
  # define_singleton_method). HTML::Builder and HTML::SAX, which the gem
  # declares here, are HTML4's: require "nokogiri/html4/builder" and
  # "nokogiri/html4/sax" define them.
  class << self
    def HTML(...)
      Nokogiri::HTML4(...)
    end
  end
end
