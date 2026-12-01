/*
 * Sistema de Liquidación de Sueldos
 * Copyright (C) 2026
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#ifndef FORMULAENGINE_H
#define FORMULAENGINE_H

#include <QJSEngine>
#include <QJSValue>
#include <QObject>
#include <QRegularExpression>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

/**
 * @brief Wrapper around QJSEngine for evaluating payroll formulas safely.
 *
 * Supports:
 * - Basic math: +, -, *, /, %
 * - Built-in functions: round, max, min, abs, int, float
 * - Custom functions: sumar_q, promedio_q, max_q, min_q, cant_q
 * - Historical functions: sumatoria_mes, maximo_semestre, etc.
 * - Dynamic variable resolution via context
 */
class FormulaEngine : public QObject {
  Q_OBJECT

public:
  explicit FormulaEngine(QObject *parent = nullptr);
  ~FormulaEngine();

  /// Set the evaluation context (variable name -> value)
  void setContext(const QVariantMap &context);

  /// Update a single variable in the current context
  void setVariable(const QString &name, const QVariant &value);

  /// Get a variable from the current context
  QVariant getVariable(const QString &name) const;
  /// Like getVariable(), but falls back to a case-insensitive match on the code.
  QVariant findVariable(const QString &name) const;
  /// Set one value on env.quincenas[index] without rebuilding the whole env object.
  void setEnvQuincenaValue(int index, const QString &key, double value);

  /// Register a callable JS function in the engine
  void registerFunction(const QString &name, QJSValue callable);

  /// Evaluate a formula string and return the result
  QVariant evaluate(const QString &formula, QString *error = nullptr);

  /// Register custom user-defined functions from DB
  void registerCustomFunctions(const QVariantList &functions);

  /// Set the 'env' global object for user functions
  void setEnvObject(const QVariantMap &envData);

  /// Evaluate a boolean condition
  bool evaluateCondition(const QString &condition, QString *error = nullptr);

  /// Evaluate a raw JS script without tracking auto-initialized variables
  void evaluateScript(const QString &script);

  struct AutoInitEntry {
    QString varName;
    QString formula;
    QString conceptCode;
    QString conceptDescription;
  };

  /// Set the concept currently being evaluated (for rich error and warning tracing)
  void setCurrentConcept(const QString &code, const QString &description = QString());
  QString currentConceptCode() const;
  QString currentConceptDescription() const;

  /// Returns detailed entries of auto-initialized variables with concept tracking
  QList<AutoInitEntry> autoInitEntries() const;

  /// Clear all variables and reset the engine
  void reset();

  /// Returns list of variable names that were auto-initialized to 0.0
  /// during the last evaluate() call (potential typos)
  QStringList autoInitializedVars() const;

  /// Returns map of auto-initialized var name -> formula where it appeared
  QMap<QString, QString> autoInitializedVarContexts() const;

  /// Clear the auto-initialized tracking list
  void clearAutoInitializedVars();

  /// Suggest the closest matching variable name from the context
  /// Returns empty string if no close match found (Levenshtein distance > 3)
  QString suggestVariable(const QString &typo) const;

private:
  void setupBuiltinFunctions();
  void syncContextToEngine();

  QJSEngine *m_engine = nullptr;
  QVariantMap m_context;
  bool m_contextDirty = true;
  QSet<QString> m_autoInitialized;
  QMap<QString, QString> m_autoInitializedContexts; // varName -> formula
  QString m_currentConceptCode;
  QString m_currentConceptDescription;
  QList<AutoInitEntry> m_autoInitEntries;
};

#endif // FORMULAENGINE_H
