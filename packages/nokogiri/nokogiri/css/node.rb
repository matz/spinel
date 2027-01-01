# frozen_string_literal: true

module Nokogiri
  module CSS
    class Node # :nodoc:
      ALLOW_COMBINATOR_ON_SELF = [:DIRECT_ADJACENT_SELECTOR, :FOLLOWING_SELECTOR, :CHILD_SELECTOR]

      # Get the type of this node
      attr_accessor :type
      # Get the value of this node
      attr_accessor :value

      # Create a new Node with +type+ and +value+
      def initialize(type, value)
        @type = type
        @value = value
      end

      # Accept +visitor+
      def accept(visitor)
        # spinel: each visit by name (the gem sends :"visit_#{type.downcase}",
        # a computed name that reaches every one-argument method of the program)
        case type
        when :FUNCTION then visitor.visit_function(self)
        when :NOT then visitor.visit_not(self)
        when :ID then visitor.visit_id(self)
        when :ATTRIBUTE_CONDITION then visitor.visit_attribute_condition(self)
        when :PSEUDO_CLASS then visitor.visit_pseudo_class(self)
        when :CLASS_CONDITION then visitor.visit_class_condition(self)
        when :COMBINATOR then visitor.visit_combinator(self)
        when :DIRECT_ADJACENT_SELECTOR then visitor.visit_direct_adjacent_selector(self)
        when :FOLLOWING_SELECTOR then visitor.visit_following_selector(self)
        when :DESCENDANT_SELECTOR then visitor.visit_descendant_selector(self)
        when :CHILD_SELECTOR then visitor.visit_child_selector(self)
        when :CONDITIONAL_SELECTOR then visitor.visit_conditional_selector(self)
        when :ELEMENT_NAME then visitor.visit_element_name(self)
        when :ATTRIB_NAME then visitor.visit_attrib_name(self)
        else raise NoMethodError, "undefined method 'visit_#{type.to_s.downcase}' for an instance of #{visitor.class}"
        end
      end

      ###
      # Convert this CSS node to xpath with +prefix+ using +visitor+
      def to_xpath(visitor)
        prefix = if ALLOW_COMBINATOR_ON_SELF.include?(type) && value.first.nil?
          "."
        else
          visitor.prefix
        end
        prefix + visitor.accept(self)
      end

      # Find a node by type using +types+
      def find_by_type(types)
        matches = []
        matches << self if to_type == types
        @value.each do |v|
          matches += v.find_by_type(types) if v.respond_to?(:find_by_type)
        end
        matches
      end

      # Convert to_type
      def to_type
        [@type] + @value.filter_map do |n|
          n.to_type if n.respond_to?(:to_type)
        end
      end

      # Convert to array
      def to_a
        [@type] + @value.map { |n| n.respond_to?(:to_a) ? n.to_a : [n] }
      end
    end
  end
end
