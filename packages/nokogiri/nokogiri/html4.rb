# coding: utf-8
# frozen_string_literal: true

module Nokogiri
  class << self
    # Convenience method for Nokogiri::HTML4::Document.parse
    def HTML4(...)
      Nokogiri::HTML4::Document.parse(...)
    end
  end

  # Since v1.12.0
  #
  # 💡 Before v1.12.0, Nokogiri::HTML4 did not exist, and Nokogiri::HTML was the module/namespace
  # for parsing HTML.
  module HTML4
    class << self
      # Convenience method for Nokogiri::HTML4::Document.parse
      def parse(...)
        Document.parse(...)
      end

      # Convenience method for Nokogiri::HTML4::DocumentFragment.parse
      def fragment(...)
        HTML4::DocumentFragment.parse(...)
      end
    end

    # Instance of Nokogiri::HTML4::EntityLookup
    NamedCharacters = EntityLookup.new
  end
end

require_relative "html4/entity_lookup"
require_relative "html4/document"
require_relative "html4/document_fragment"
# spinel: loaded on their own request (as xml.rb's SAX and Builder):
#   require "nokogiri/html4/sax"      HTML4::SAX, and HTML4 parsing of an IO
#   require "nokogiri/html4/builder"  HTML4::Builder
require_relative "html4/element_description"
require_relative "html4/element_description_defaults"
