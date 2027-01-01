# frozen_string_literal: true

module Nokogiri
  module XML
    # :nodoc: all
    module PP
      module Node
        COLLECTIONS = [:attribute_nodes, :children]

        def inspect
          # handle the case where an exception is thrown during object construction
          if respond_to?(:data_ptr?) && !data_ptr?
            return "#<#{self.class}:#{format("0x%x", object_id)} (no data)>"
          end

          attributes = inspect_attributes.reject do |x|
            attribute = inspect_attribute_value(x)
            !attribute || (attribute.respond_to?(:empty?) && attribute.empty?)
          rescue NoMethodError
            true
          end
          attributes = if inspect_attributes.length == 1
            inspect_attribute_value(attributes.first).inspect
          else
            attributes.map do |attribute|
              "#{attribute}=#{inspect_attribute_value(attribute).inspect}"
            end.join(" ")
          end
          "#<#{self.class}:#{format("0x%x", object_id)} #{attributes}>"
        end

        # spinel: each of the names inspect_attributes lists, by name (the gem
        # sends the Symbol, which reaches every method of the program)
        def inspect_attribute_value(attribute) # :nodoc:
          case attribute
          when :name then self.name
          when :namespace then namespace
          when :value then value
          when :attribute_nodes then attribute_nodes
          when :children then children
          when :prefix then prefix
          when :href then href
          when :type then type
          when :occur then occur
          when :to_s then to_s
          else raise NoMethodError.new("undefined method '#{attribute}' for an instance of #{self.class}", attribute)
          end
        end

        def pretty_print(pp)
          nice_name = self.class.name.split("::").last
          pp.group(2, "#(#{nice_name}:#{format("0x%x", object_id)} {", "})") do
            pp.breakable

            attrs = inspect_attributes.filter_map do |t|
              [t, inspect_attribute_value(t)] if respond_to?(t)
            end.find_all do |x|
              if x.last
                if COLLECTIONS.include?(x.first)
                  !x.last.empty?
                else
                  true
                end
              end
            end

            if inspect_attributes.length == 1
              pp.pp(attrs.first.last)
            else
              pp.seplist(attrs) do |v|
                if COLLECTIONS.include?(v.first)
                  pp.group(2, "#{v.first} = [", "]") do
                    pp.breakable
                    pp.seplist(v.last) do |item|
                      pp.pp(item)
                    end
                  end
                else
                  pp.text("#{v.first} = ")
                  pp.pp(v.last)
                end
              end
            end

            pp.breakable
          end
        end
      end
    end
  end
end
