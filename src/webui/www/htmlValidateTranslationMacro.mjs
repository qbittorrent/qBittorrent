import { Rule, TextNode, sliceLocation } from "html-validate";

export default class TranslationMacro extends Rule {
    documentation() {
        return {
            description: "Translations in HTML must use `QBT_TR_HTML()` and must not be used in event handler attributes or `javascript:` URLs."
        };
    }

    setup() {
        this.on("attr", (event) => {
            if (typeof event.value !== "string")
                return;

            if (event.key.toLowerCase().startsWith("on") || /^\s*javascript:/i.test(event.value)) {
                for (const match of event.value.matchAll(/QBT_TR(_[A-Z]+)?\(/g))
                    this.reportMatch(event.target, "Do not use translations in event handler attributes or `javascript:` URLs.", event.value, event.valueLocation, match);
                return;
            }

            this.checkText(event.target, event.value, event.valueLocation);
        });

        this.on("dom:ready", (event) => {
            const visit = (element) => {
                // scripts are checked by ESLint
                if (element.is("script") || element.is("style"))
                    return;

                for (const child of element.childNodes) {
                    if (child instanceof TextNode)
                        this.checkText(element, child.textContent, child.location);
                }
                for (const child of element.childElements)
                    visit(child);
            };
            visit(event.document.root);
        });
    }

    checkText(node, text, location) {
        for (const match of text.matchAll(/QBT_TR(_[A-Z]+)?\(/g)) {
            if (match[1] !== "_HTML")
                this.reportMatch(node, "Use `QBT_TR_HTML()` for translations in HTML.", text, location, match);
        }
    }

    reportMatch(node, message, text, location, match) {
        this.report(node, message, sliceLocation(location, match.index, (match.index + match[0].length), text));
    }
}
