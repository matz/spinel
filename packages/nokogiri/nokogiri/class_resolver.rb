# coding: utf-8
# frozen_string_literal: true

module Nokogiri
  #
  # Some classes in Nokogiri are namespaced as a group, for example
  # Document, DocumentFragment, and Builder.
  #
  # It's sometimes necessary to look up the related class, e.g.:
  #
  #   XML::Builder → XML::Document
  #   HTML4::Builder → HTML4::Document
  #   HTML5::Document → HTML5::DocumentFragment
  #
  # This module is included into those key classes who need to do this.
  #
  module ClassResolver
    # #related_class restricts matching namespaces to those matching this set.
    # spinel: an Array (the gem's is a Set, whose class a program then carries whole)
    VALID_NAMESPACES = ["HTML", "HTML4", "HTML5", "XML", "SAX"].freeze

    # :call-seq:
    #   related_class(class_name) → Class
    #
    # Find a class constant within the
    #
    # Some examples:
    #
    #   Nokogiri::XML::Document.new.related_class("DocumentFragment")
    #   # => Nokogiri::XML::DocumentFragment
    #   Nokogiri::HTML4::Document.new.related_class("DocumentFragment")
    #   # => Nokogiri::HTML4::DocumentFragment
    #
    # Note this will also work for subclasses that follow the same convention, e.g.:
    #
    #   Loofah::HTML::Document.new.related_class("DocumentFragment")
    #   # => Loofah::HTML::DocumentFragment
    #
    # And even if it's a subclass, this will iterate through the superclasses:
    #
    #   class ThisIsATopLevelClass < Nokogiri::HTML4::Builder ; end
    #   ThisIsATopLevelClass.new.related_class("Document")
    #   # => Nokogiri::HTML4::Document
    #
    def related_class(class_name)
      # spinel: by names, without climbing the class objects (spinel has none
      # for an anonymous superclass, as Struct.new's are): the class's own
      # namespace, then that of the Nokogiri class it is a kind of, most
      # specific first -- the namespaces the gem meets as it climbs.
      klass = related_class_in(self.class.name, class_name)
      return klass if klass

      ["HTML5", "HTML4", "XML"].each do |namespace|
        ["Document", "DocumentFragment", "Builder"].each do |base|
          path = "Nokogiri::#{namespace}::#{base}"
          next unless Object.const_defined?(path) && is_a?(Object.const_get(path))

          klass = related_class_in(path, class_name)
          return klass if klass
        end
      end
      nil
    end

    private

    def related_class_in(class_path, class_name)
      return unless class_path

      namespace_path = class_path.split("::")[0..-2]
      return unless VALID_NAMESPACES.include?(namespace_path.last)

      begin
        Object.const_get((namespace_path << class_name).join("::"))
      rescue NameError
        nil
      end
    end
  end
end
