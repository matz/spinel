# frozen_string_literal: true

module Nokogiri
  module XML
    class Node
      ###
      # Save options for serializing nodes.
      # See the method group entitled Node@Serialization+and+Generating+Output for usage.
      class SaveOptions
        # Format serialized xml
        FORMAT          = 1
        # Do not include declarations
        NO_DECLARATION  = 2
        # Do not include empty tags
        NO_EMPTY_TAGS   = 4
        # Do not save XHTML
        NO_XHTML        = 8
        # Save as XHTML
        AS_XHTML        = 16
        # Save as XML
        AS_XML          = 32
        # Save as HTML
        AS_HTML         = 64

        if false
          # Save builder created document
          AS_BUILDER = 128
          # the default for XML documents
          DEFAULT_XML  = AS_XML # https://github.com/sparklemotion/nokogiri/issues/#issue/415
          # the default for HTML document
          DEFAULT_HTML = NO_DECLARATION | NO_EMPTY_TAGS | AS_HTML
          # the default for XHTML document
          DEFAULT_XHTML = NO_DECLARATION | AS_XHTML
        else
          # the default for XML documents
          DEFAULT_XML  = FORMAT | AS_XML
          # the default for HTML document
          DEFAULT_HTML = FORMAT | NO_DECLARATION | NO_EMPTY_TAGS | AS_HTML
          # the default for XHTML document
          DEFAULT_XHTML = FORMAT | NO_DECLARATION | AS_XHTML
        end

        # Integer representation of the SaveOptions
        attr_reader :options

        # Create a new SaveOptions object with +options+
        def initialize(options = 0)
          @options = options
        end

        # spinel: (Nokogiri.jruby? is false: the libxml2 constants, as the gem's
        # CRuby branch above defines them)
        # spinel: the two methods the gem defines for each constant by class_eval
        # of a String, written out
        def format
          @options |= FORMAT
          self
        end

        def format?
          FORMAT & @options == FORMAT
        end

        def no_declaration
          @options |= NO_DECLARATION
          self
        end

        def no_declaration?
          NO_DECLARATION & @options == NO_DECLARATION
        end

        def no_empty_tags
          @options |= NO_EMPTY_TAGS
          self
        end

        def no_empty_tags?
          NO_EMPTY_TAGS & @options == NO_EMPTY_TAGS
        end

        def no_xhtml
          @options |= NO_XHTML
          self
        end

        def no_xhtml?
          NO_XHTML & @options == NO_XHTML
        end

        def as_xhtml
          @options |= AS_XHTML
          self
        end

        def as_xhtml?
          AS_XHTML & @options == AS_XHTML
        end

        def as_xml
          @options |= AS_XML
          self
        end

        def as_xml?
          AS_XML & @options == AS_XML
        end

        def as_html
          @options |= AS_HTML
          self
        end

        def as_html?
          AS_HTML & @options == AS_HTML
        end

        def default_xml
          @options |= DEFAULT_XML
          self
        end

        def default_xml?
          DEFAULT_XML & @options == DEFAULT_XML
        end

        def default_html
          @options |= DEFAULT_HTML
          self
        end

        def default_html?
          DEFAULT_HTML & @options == DEFAULT_HTML
        end

        def default_xhtml
          @options |= DEFAULT_XHTML
          self
        end

        def default_xhtml?
          DEFAULT_XHTML & @options == DEFAULT_XHTML
        end

        alias_method :to_i, :options

        def inspect
          options = []
          # spinel: each predicate by name (the gem sends :"#{k.downcase}?" for each constant)
          options << :format if format?
          options << :no_declaration if no_declaration?
          options << :no_empty_tags if no_empty_tags?
          options << :no_xhtml if no_xhtml?
          options << :as_xhtml if as_xhtml?
          options << :as_xml if as_xml?
          options << :as_html if as_html?
          options << :default_xml if default_xml?
          options << :default_html if default_html?
          options << :default_xhtml if default_xhtml?
          super.sub(/>$/, " " + options.join(", ") + ">")
        end
      end
    end
  end
end
