;;; -*- lexical-binding: t; -*-
;; zux-mode.el --- Major mode for the Zux language
;; Author: ChatGPT (GPT-6) - OpenAI
;; Human Reviewer: jmnuf
;; Version: 0.10
;; Keywords: languages

;;; Commentary:
;;
;; Major mode for editing Zux source files.
;;
;; Syntax:
;;   :label       Label
;;   .label       SubLabel
;;   'a           Character constant
;;   '\n          Escaped character constant
;;   `... '       Multiline string
;;
;;; Code:

(require 'font-lock)

(defgroup zux nil
  "Major mode for the Zux language."
  :group 'languages)

(defcustom zux-indent-offset 2
  "Number of spaces to indent after a label."
  :type 'integer
  :group 'zux)

(defcustom zux-keywords
  '("halt" "quit" "import"
    "jmp" "jnz" "jz"
    "call" "ret"
    "push" "dup" "dup2"
    "swap" "drop2"
    "frot" "brot" "drop"
    "add" "sub" "mlt" "div")
  "Keywords recognized by `zux-mode'.

Add additional keywords to this list."
  :type '(repeat string)
  :group 'zux)

(defconst zux--control-flow-keywords
  '("jmp" "jnz" "jz" "call")
  "Keywords that do not introduce an indented block.")

;;; Syntax table

(defvar zux-mode-syntax-table
  (let ((table (make-syntax-table)))
    ;; Delimiters are handled by syntax propertization.
    (modify-syntax-entry ?` "." table)
    (modify-syntax-entry ?' "." table)
    (modify-syntax-entry ?_ "_" table)

    (modify-syntax-entry ?/ ". 12" table)
    (modify-syntax-entry ?\n ">" table)
    table)
  "Syntax table for `zux-mode'.")

;;; Syntax propertization

(defun zux--syntax-propertize (start end)
  "Recognize Zux strings between backticks and apostrophes."
  (save-excursion
    (remove-text-properties start end '(syntax-table nil))
    (goto-char (point-min))
    (let ((in-string nil))
      (while (re-search-forward "[`']" end t)
        (let* ((pos (1- (point)))
               (char (char-after pos))
               (escaped
                (let ((p (1- pos))
                      (count 0))
                  (while (and (>= p (point-min))
                              (= (char-after p) ?\\))
                    (setq count (1+ count)
                          p (1- p)))
                  (= (% count 2) 1))))
          (unless escaped
            (cond
             ;; Opening backtick.
             ((and (not in-string) (= char ?`))
              (when (>= pos start)
                (put-text-property
                 pos (1+ pos)
                 'syntax-table (string-to-syntax "|")))
              (setq in-string t))

             ;; Closing apostrophe.
             ((and in-string (= char ?'))
              (when (>= pos start)
                (put-text-property
                 pos (1+ pos)
                 'syntax-table (string-to-syntax "|")))
              (setq in-string nil)))))))))

;;; Font locking

(defun zux--keyword-regexp ()
  "Build a regexp matching all Zux keywords."
  (regexp-opt zux-keywords 'words))

(defconst zux--label-regexp
  "[:.][[:alnum:]_][[:alnum:]_]*"
  "Regexp matching Zux labels.")

(defconst zux--char-regexp
  "'\\(?:\\\\.\\|.\\)"
  "Regexp matching Zux character constants.")

(defun zux--font-lock-keywords ()
  "Return font-lock rules for `zux-mode'."
  `(
    ;; Language keywords.
    (,(zux--keyword-regexp)
     . font-lock-keyword-face)

    ;; Labels.
    (,zux--label-regexp
     . font-lock-function-name-face)

    ;; Character constants.
    (,zux--char-regexp
     . font-lock-constant-face)))

;;; Indentation

(defun zux--line-label-p ()
  "Return non-nil if the current line defines a label."
  (save-excursion
    (back-to-indentation)
    (looking-at ":\\(?:[[:alnum:]_][[:alnum:]_]*\\)")))

(defun zux--line-sublabel-p ()
  "Return non-nil if the current line defines a sublabel."
  (save-excursion
    (back-to-indentation)
    (looking-at "\\.[[:alnum:]_]+")))

(defun zux--line-any-label-p ()
  "Return non-nil if the current line defines any kind of label."
  (or (zux--line-label-p)
      (zux--line-sublabel-p)))

(defun zux--line-control-flow-p ()
  "Return non-nil if the current line starts with a control-flow keyword."
  (save-excursion
    (back-to-indentation)
    (looking-at
     (concat
      (regexp-opt zux--control-flow-keywords 'words)
      "\\_>"))))

(defun zux--previous-line-info ()
  "Return (INDENT LABEL CONTROL-FLOW) for the previous nonblank line."
  (save-excursion
    (let ((found nil)
          indent
          label
          control-flow)
      (while (and (not found) (= (forward-line -1) 0))
        (unless (looking-at-p "^[ \t]*$")
          (setq found t
                indent (current-indentation)
                label (zux--line-any-label-p)
                control-flow (zux--line-control-flow-p))))
      (when found
        (list indent label control-flow)))))


(defun zux-indent-line ()
  "Indent the current line according to Zux indentation rules."
  (interactive)
  (let* ((info (zux--previous-line-info))
         (previous-indent (or (car info) 0))
         (previous-label (cadr info))
         (current-label (zux--line-label-p))
         (current-sublabel (zux--line-sublabel-p))
         (indent
          (cond
           ;; Main labels return to the surrounding indentation.
           (current-label
            (if previous-label
                previous-indent
              (max 0 (- previous-indent zux-indent-offset))))

           ;; Sublabels retain their current scope indentation,
           ;; but discard one level of previous sublabel indentation.
           (current-sublabel
            (if (> previous-indent zux-indent-offset)
                (- previous-indent zux-indent-offset)
              previous-indent))

           ;; Both label types introduce another indentation level.
           (previous-label
            (+ previous-indent zux-indent-offset))

           ;; Otherwise preserve the previous indentation.
           (t previous-indent)))
         (offset (- (current-column) (current-indentation))))

    (indent-line-to indent)

    ;; Preserve point's relative position when possible.
    (when (> offset 0)
      (move-to-column (+ indent offset)))))


;;; Major mode definition

;;;###autoload
(define-derived-mode zux-mode prog-mode "Zux"
  "Major mode for editing Zux source code."

  :syntax-table zux-mode-syntax-table

  ;; Syntax highlighting.
  (setq-local font-lock-defaults
            (list (zux--font-lock-keywords)))

  ;; Multiline strings.
  (setq-local syntax-propertize-function
              #'zux--syntax-propertize)

  ;; Indentation.
  (setq-local indent-line-function
              #'zux-indent-line)

  ;; Basic editing configuration.
  (setq-local comment-start "//")
  (setq-local comment-end "")
  (setq-local comment-start-skip "//+\\s-*")

  (setq-local tab-width zux-indent-offset)
  (setq-local indent-tabs-mode nil))

(provide 'zux-mode)

;;; zux-mode.el ends here
